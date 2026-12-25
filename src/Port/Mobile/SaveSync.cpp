#include "Port/Mobile/SaveSync.h"

#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <map>
#include <mutex>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <random>
#include <set>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <vector>
#if defined(__APPLE__) && !defined(SAVESYNC_PLAIN_MDNS)   // defined: the other systems' way, for trying it on a Mac
#define SAVESYNC_BONJOUR
#include <dns_sd.h>
#endif

namespace
{
using Clock = std::chrono::steady_clock;

const char kLabel[] = "Sync saves";
const long long kSlack = 2;       // seconds: some file systems keep times to 2
const long long kTogether = 60;   // a save and its OBSE co-save are written within this
const long long kMaxSave = 512LL << 20;

std::atomic<bool> g_bOffered, g_bRunning, g_bArrived;
std::mutex g_kLock;       // the two below
std::string g_kLabel;     // empty: kLabel
Clock::time_point g_kLabelEnds = Clock::time_point::max();

void Say(const std::string& akText, bool abLast = false)
{
    std::lock_guard<std::mutex> l(g_kLock);
    g_kLabel = akText;
    g_kLabelEnds = abLast ? Clock::now() + std::chrono::seconds(8) : Clock::time_point::max();
    if (abLast)
        fprintf(stderr, "Save sync: %s\n", akText.c_str());
}

std::string UserFolder()
{
    const char* p = getenv("VIBLIVION_USER_DIR");
    return p ? p : ".";
}

// ---- the computers this device knows: <user folder>/SaveSync.txt ----

struct Computer
{
    std::string kId, kName, kHost;   // kHost: an IPv4 address
    int iPort = 0;
};

struct Settings
{
    std::string kServer;                       // "server <address>[:port]": used instead of looking for one
    std::map<std::string, std::string> kKeys;   // this device's key for each computer, by its id
};

const int kUsualPort = 27416;

bool IsHex(const std::string& k)
{
    return k.size() == 32 && k.find_first_not_of("0123456789abcdef") == std::string::npos;
}

Settings LoadSettings()
{
    Settings s;
    if (FILE* f = fopen((UserFolder() + "/SaveSync.txt").c_str(), "r"))
    {
        char ac[512];
        while (fgets(ac, sizeof(ac), f))
        {
            ac[strcspn(ac, "\r\n")] = 0;
            const std::string k = ac;
            if (k.compare(0, 7, "server ") == 0)
                s.kServer = k.substr(7);
            else if (k.compare(0, 9, "computer ") == 0 && k.size() >= 74 && IsHex(k.substr(9, 32)) &&
                     IsHex(k.substr(42, 32)))
                s.kKeys[k.substr(9, 32)] = k.substr(42, 32);
        }
        fclose(f);
    }
    return s;
}

void SaveSettings(const Settings& s)
{
    const std::string kPath = UserFolder() + "/SaveSync.txt", kNew = kPath + ".new";
    FILE* f = fopen(kNew.c_str(), "w");
    if (!f)
        return;
    fprintf(f, "# Sync saves. \"server 192.168.1.10\" (the computer's address) skips looking for it on the network.\n");
    if (!s.kServer.empty())
        fprintf(f, "server %s\n", s.kServer.c_str());
    for (const auto& k : s.kKeys)
        fprintf(f, "computer %s %s\n", k.first.c_str(), k.second.c_str());
    if (!fclose(f))
        rename(kNew.c_str(), kPath.c_str());
}

std::string RandomHex()
{
    std::random_device kRandom;
    std::string k;
    char ac[9];
    for (int i = 0; i < 4; ++i)
    {
        snprintf(ac, sizeof(ac), "%08x", (unsigned)kRandom());
        k += ac;
    }
    return k;
}

// ---- finding the computer ----

#ifdef SAVESYNC_BONJOUR
// Apple's devices only let an app look for the services its Info.plist names, through the system's Bonjour.
struct Found
{
    Computer kComputer;
    bool bResolved = false;
};

void DNSSD_API OnResolved(DNSServiceRef, DNSServiceFlags, uint32_t, DNSServiceErrorType aeError, const char*,
                          const char* apHost, uint16_t auiPort, uint16_t auiText, const unsigned char* apText,
                          void* apUser)
{
    Found* p = (Found*)apUser;
    if (aeError)
        return;
    uint8_t uiLength = 0;
    if (const void* pId = TXTRecordGetValuePtr(auiText, apText, "id", &uiLength))
        p->kComputer.kId.assign((const char*)pId, uiLength);
    p->kComputer.iPort = ntohs(auiPort);
    addrinfo kHints = {}, *pList = nullptr;
    kHints.ai_family = AF_INET;
    kHints.ai_socktype = SOCK_STREAM;
    if (!getaddrinfo(apHost, nullptr, &kHints, &pList) && pList)
    {
        char ac[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &((sockaddr_in*)pList->ai_addr)->sin_addr, ac, sizeof(ac)))
            p->kComputer.kHost = ac;
    }
    if (pList)
        freeaddrinfo(pList);
    p->bResolved = true;
}

struct Service
{
    uint32_t uiInterface;
    std::string kName, kType, kDomain;
};

void DNSSD_API OnBrowsed(DNSServiceRef, DNSServiceFlags auiFlags, uint32_t auiInterface, DNSServiceErrorType aeError,
                         const char* apName, const char* apType, const char* apDomain, void* apUser)
{
    if (!aeError && (auiFlags & kDNSServiceFlagsAdd))
        ((std::vector<Service>*)apUser)->push_back({auiInterface, apName, apType, apDomain});
}

// Handles what comes for apRef within aiMs; false when nothing did.
bool Pump(DNSServiceRef apRef, int aiMs)
{
    pollfd k = {DNSServiceRefSockFD(apRef), POLLIN, 0};
    return poll(&k, 1, aiMs) > 0 && !DNSServiceProcessResult(apRef);
}

std::vector<Computer> Look()
{
    std::vector<Computer> kFound;
    std::vector<Service> kServices;
    DNSServiceRef pBrowse = nullptr;
    if (DNSServiceBrowse(&pBrowse, 0, 0, "_viblivion-save._tcp", nullptr, OnBrowsed, &kServices))
        return kFound;
    // Long enough for the player to answer iOS's question about the local network, the first time.
    const auto kUntil = Clock::now() + std::chrono::seconds(20);
    size_t uiNext = 0;
    while (kFound.empty() && Clock::now() < kUntil)
    {
        while (Pump(pBrowse, uiNext < kServices.size() ? 300 : 500))
        {
        }
        for (; uiNext < kServices.size(); ++uiNext)
        {
            const Service& s = kServices[uiNext];
            Found k;
            DNSServiceRef pResolve = nullptr;
            if (DNSServiceResolve(&pResolve, 0, s.uiInterface, s.kName.c_str(), s.kType.c_str(), s.kDomain.c_str(),
                                  OnResolved, &k))
                continue;
            for (int i = 0; i < 6 && !k.bResolved; ++i)
                Pump(pResolve, 500);
            DNSServiceRefDeallocate(pResolve);
            if (!k.kComputer.kHost.empty())
                kFound.push_back(k.kComputer);
        }
    }
    DNSServiceRefDeallocate(pBrowse);
    return kFound;
}
#else
// Multicast DNS, as a plain resolver asks (RFC 6762, 6.7): the answers come straight back to this socket, so Android
// needs no multicast lock for them.

unsigned Get16(const std::string& k, size_t i) { return (unsigned char)k[i] << 8 | (unsigned char)k[i + 1]; }

// The name at arAt as text, lower case; arAt moves past it.
bool ReadName(const std::string& k, size_t& arAt, std::string& arName)
{
    size_t uiAt = arAt;
    bool bJumped = false;
    arName.clear();
    for (int iSteps = 0; iSteps < 64 && uiAt < k.size(); ++iSteps)
    {
        const unsigned n = (unsigned char)k[uiAt];
        if ((n & 0xC0) == 0xC0)
        {
            if (uiAt + 1 >= k.size())
                return false;
            if (!bJumped)
                arAt = uiAt + 2;
            bJumped = true;
            uiAt = (n & 0x3F) << 8 | (unsigned char)k[uiAt + 1];
            continue;
        }
        if (n > 63 || uiAt + 1 + n > k.size())
            return false;
        if (!n)
        {
            if (!bJumped)
                arAt = uiAt + 1;
            return true;
        }
        for (unsigned i = 0; i < n; ++i)
            arName += (char)tolower((unsigned char)k[uiAt + 1 + i]);
        arName += '.';
        uiAt += 1 + n;
    }
    return false;
}

const char kServiceName[] = "_viblivion-save._tcp.local.";

// The port and id of the service in an answer.
bool ReadAnswer(const std::string& k, Computer& arComputer)
{
    if (k.size() < 12 || !(k[2] & 0x80))
        return false;
    size_t uiAt = 12;
    std::string kName;
    for (unsigned n = Get16(k, 4); n; --n)
    {
        if (!ReadName(k, uiAt, kName) || uiAt + 4 > k.size())
            return false;
        uiAt += 4;
    }
    const size_t uiService = sizeof(kServiceName) - 1;
    for (unsigned n = Get16(k, 6) + Get16(k, 8) + Get16(k, 10); n; --n)
    {
        if (!ReadName(k, uiAt, kName) || uiAt + 10 > k.size())
            break;
        const unsigned uiType = Get16(k, uiAt), uiLength = Get16(k, uiAt + 8);
        uiAt += 10;
        if (uiAt + uiLength > k.size())
            break;
        if (kName.size() > uiService && !kName.compare(kName.size() - uiService, uiService, kServiceName))
        {
            if (uiType == 33 && uiLength > 6)
                arComputer.iPort = (int)Get16(k, uiAt + 4);
            for (size_t i = uiAt; uiType == 16 && i < uiAt + uiLength; i += 1 + (unsigned char)k[i])
                if (!k.compare(i + 1, 3, "id="))
                    arComputer.kId = k.substr(i + 4, std::min<size_t>(32, uiAt + uiLength - i - 4));
        }
        uiAt += uiLength;
    }
    return arComputer.iPort != 0;
}

std::vector<Computer> Look()
{
    std::vector<Computer> kFound;
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return kFound;
    fcntl(s, F_SETFD, FD_CLOEXEC);
    std::string kQuery("\0\1\0\0\0\1\0\0\0\0\0\0", 12);
    kQuery += std::string("\x0f_viblivion-save\4_tcp\5local\0\0\x0c\0\1", 15 + 1 + 5 + 6 + 1 + 4);
    sockaddr_in kGroup = {};
    kGroup.sin_family = AF_INET;
    kGroup.sin_port = htons(5353);
    inet_pton(AF_INET, "224.0.0.251", &kGroup.sin_addr);
    const auto kUntil = Clock::now() + std::chrono::seconds(6);
    while (kFound.empty() && Clock::now() < kUntil)
    {
        ifaddrs* pList = nullptr;   // on every network: Wi-Fi, or this phone's own hotspot
        if (!getifaddrs(&pList))
        {
            for (ifaddrs* p = pList; p; p = p->ifa_next)
            {
                if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET || !(p->ifa_flags & IFF_UP) ||
                    !(p->ifa_flags & IFF_MULTICAST) || (p->ifa_flags & IFF_LOOPBACK))
                    continue;
                setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &((sockaddr_in*)p->ifa_addr)->sin_addr, sizeof(in_addr));
                sendto(s, kQuery.data(), kQuery.size(), 0, (sockaddr*)&kGroup, sizeof(kGroup));
            }
            freeifaddrs(pList);
        }
        const auto kAgain = Clock::now() + std::chrono::milliseconds(1000);
        while (Clock::now() < kAgain)
        {
            pollfd k = {s, POLLIN, 0};
            if (poll(&k, 1, 200) <= 0)
                continue;
            char ac[9000];
            sockaddr_in kFrom = {};
            socklen_t uiLength = sizeof(kFrom);
            const ssize_t n = recvfrom(s, ac, sizeof(ac), 0, (sockaddr*)&kFrom, &uiLength);
            Computer c;
            char acHost[INET_ADDRSTRLEN];
            if (n <= 0 || !ReadAnswer(std::string(ac, (size_t)n), c) ||
                !inet_ntop(AF_INET, &kFrom.sin_addr, acHost, sizeof(acHost)))
                continue;
            c.kHost = acHost;
            bool bNew = true;
            for (const Computer& o : kFound)
                bNew &= o.kHost != c.kHost || o.iPort != c.iPort;
            if (bNew)
                kFound.push_back(c);
        }
    }
    close(s);
    return kFound;
}
#endif

// ---- HTTP ----

struct Answer
{
    int iStatus = 0;   // 0: no answer
    std::string kBody;
};

std::string Encode(const std::string& k)
{
    std::string kOut;
    char ac[4];
    for (unsigned char c : k)
    {
        if (isalnum(c) || strchr("-_.~", c))
            kOut += (char)c;
        else
        {
            snprintf(ac, sizeof(ac), "%%%02X", c);
            kOut += ac;
        }
    }
    return kOut;
}

int Connect(const Computer& c)
{
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
        return -1;
    fcntl(s, F_SETFD, FD_CLOEXEC);
    sockaddr_in kTo = {};
    kTo.sin_family = AF_INET;
    kTo.sin_port = htons((uint16_t)c.iPort);
    const int iFlags = fcntl(s, F_GETFL);
    fcntl(s, F_SETFL, iFlags | O_NONBLOCK);
    bool bOpen = inet_pton(AF_INET, c.kHost.c_str(), &kTo.sin_addr) == 1;
    if (bOpen && connect(s, (sockaddr*)&kTo, sizeof(kTo)))
    {
        pollfd k = {s, POLLOUT, 0};
        int iError = 1;
        socklen_t uiLength = sizeof(iError);
        bOpen = errno == EINPROGRESS && poll(&k, 1, 5000) > 0 &&
                !getsockopt(s, SOL_SOCKET, SO_ERROR, &iError, &uiLength) && !iError;
    }
    if (!bOpen)
    {
        close(s);
        return -1;
    }
    fcntl(s, F_SETFL, iFlags);
    const timeval kWait = {20, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &kWait, sizeof(kWait));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &kWait, sizeof(kWait));
#ifdef SO_NOSIGPIPE
    const int iOn = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &iOn, sizeof(iOn));
#endif
    return s;
}

bool SendAll(int s, const char* p, size_t n)
{
#ifdef MSG_NOSIGNAL
    const int iFlags = MSG_NOSIGNAL;
#else
    const int iFlags = 0;
#endif
    while (n)
    {
        const ssize_t i = send(s, p, n, iFlags);
        if (i <= 0)
            return false;
        p += i;
        n -= (size_t)i;
    }
    return true;
}

// One request. apOut: where a 200's body goes instead of kBody.
Answer Ask(const Computer& c, const std::string& akKey, const char* apMethod, const std::string& akPath,
           const std::string& akHeaders = std::string(), const std::string& akBody = std::string(),
           FILE* apOut = nullptr)
{
    Answer a;
    const int s = Connect(c);
    if (s < 0)
        return a;
    std::string kHead = std::string(apMethod) + " " + akPath + " HTTP/1.1\r\nHost: " + c.kHost +
                        "\r\nConnection: close\r\n" + akHeaders + "Content-Length: " + std::to_string(akBody.size()) +
                        "\r\n";
    if (!akKey.empty())
        kHead += "Authorization: Bearer " + akKey + "\r\n";
    kHead += "\r\n";
    // A refusal can come before all of the body went: the answer counts, whether or not it was sent.
    if (SendAll(s, kHead.data(), kHead.size()))
        SendAll(s, akBody.data(), akBody.size());
    std::string k;
    size_t uiEnd = std::string::npos;
    std::vector<char> ac(1 << 16);
    while (k.size() < 16384 && (uiEnd = k.find("\r\n\r\n")) == std::string::npos)
    {
        const ssize_t n = recv(s, ac.data(), 2048, 0);
        if (n <= 0)
            break;
        k.append(ac.data(), (size_t)n);
    }
    long long iLength = -1;
    int iStatus = 0;
    if (uiEnd != std::string::npos)
    {
        std::string kFields = k.substr(0, uiEnd);
        std::transform(kFields.begin(), kFields.end(), kFields.begin(),
                       [](unsigned char ch) { return (char)tolower(ch); });
        const size_t i = kFields.find("\r\ncontent-length:");
        if (sscanf(kFields.c_str(), "http/1.%*c %d", &iStatus) == 1 && i != std::string::npos)
            iLength = atoll(kFields.c_str() + i + 17);
        k.erase(0, uiEnd + 4);
    }
    const bool bFile = apOut && iStatus == 200;
    bool bGood = iLength >= 0 && iLength <= (bFile ? kMaxSave : 8 << 20) && (long long)k.size() <= iLength;
    if (bGood && bFile)
        bGood = fwrite(k.data(), 1, k.size(), apOut) == k.size();
    for (long long iLeft = iLength - (long long)k.size(); bGood && iLeft > 0;)
    {
        const ssize_t n = recv(s, ac.data(), (size_t)std::min<long long>((long long)ac.size(), iLeft), 0);
        if (n <= 0 || (bFile && fwrite(ac.data(), 1, (size_t)n, apOut) != (size_t)n))
            bGood = false;
        else if (!bFile)
            k.append(ac.data(), (size_t)n);
        iLeft -= n;
    }
    close(s);
    if (bGood)
    {
        a.iStatus = iStatus;
        if (!bFile)
            a.kBody = k;
    }
    return a;
}

// ---- saves ----

struct SaveFile
{
    long long iTime = 0, iSize = 0;
};
typedef std::map<std::string, SaveFile> Saves;   // by file name

bool IsSaveName(const std::string& k)
{
    if (k.empty() || k.size() > 240 || k[0] == '.' || k.find('/') != std::string::npos ||
        k.find('\\') != std::string::npos)
        return false;
    const char* p = strrchr(k.c_str(), '.');
    return p && (!strcasecmp(p, ".ess") || !strcasecmp(p, ".obse"));
}

std::string Stem(const std::string& k) { return k.substr(0, k.rfind('.')); }

bool Look(const std::string& akPath, SaveFile& arFile)
{
    struct stat k;
    if (stat(akPath.c_str(), &k) || !S_ISREG(k.st_mode))
        return false;
    arFile = {(long long)k.st_mtime, (long long)k.st_size};
    return true;
}

Saves ListHere(const std::string& akFolder)
{
    Saves k;
    if (DIR* d = opendir(akFolder.c_str()))
    {
        while (dirent* e = readdir(d))
        {
            SaveFile f;
            if (IsSaveName(e->d_name) && Look(akFolder + "/" + e->d_name, f) && f.iSize)
                k[e->d_name] = f;
        }
        closedir(d);
    }
    return k;
}

Saves ReadList(const std::string& akText)
{
    Saves k;
    for (size_t i = 0; i < akText.size();)
    {
        const size_t uiEnd = std::min(akText.find('\n', i), akText.size());
        const std::string s = akText.substr(i, uiEnd - i);
        SaveFile f;
        int iName = 0;
        if (sscanf(s.c_str(), "%lld %lld %n", &f.iTime, &f.iSize, &iName) == 2 && iName &&
            IsSaveName(s.substr((size_t)iName)))
            k[s.substr((size_t)iName)] = f;
        i = uiEnd + 1;
    }
    return k;
}

// What of a save (its stem; .ess and OBSE co-save) goes from akFrom to akTo: the files of the newer copy that are
// missing or older there. A co-save left from an older version of the save stays where it is.
void Compare(const Saves& akFrom, const Saves& akTo, std::vector<std::string>& arGo)
{
    auto Newest = [](const Saves& k) {
        std::map<std::string, long long> kNewest;
        for (const auto& f : k)
        {
            long long& t = kNewest[Stem(f.first)];
            t = std::max(t, f.second.iTime);
        }
        return kNewest;
    };
    const std::map<std::string, long long> kFrom = Newest(akFrom), kTo = Newest(akTo);
    for (const auto& f : akFrom)
    {
        const std::string kStem = Stem(f.first);
        const long long iNewest = kFrom.at(kStem);
        const auto iOther = kTo.find(kStem);
        if (iOther != kTo.end() && iOther->second > iNewest + kSlack)
            continue;   // the other copy is the newer one
        if (f.second.iTime + kTogether < iNewest)
            continue;
        const auto iThere = akTo.find(f.first);
        if (iThere == akTo.end() || iThere->second.iTime + kSlack < f.second.iTime)
            arGo.push_back(f.first);
    }
}

void MakeFolders(const std::string& akPath)
{
    for (size_t i = akPath.find('/', 1); i != std::string::npos; i = akPath.find('/', i + 1))
        mkdir(akPath.substr(0, i).c_str(), 0777);
    mkdir(akPath.c_str(), 0777);
}

bool ReadFile(const std::string& akPath, std::string& arData)
{
    FILE* f = fopen(akPath.c_str(), "rb");
    if (!f)
        return false;
    std::vector<char> ac(1 << 16);
    arData.clear();
    for (size_t n; (n = fread(ac.data(), 1, ac.size(), f)) > 0;)
        arData.append(ac.data(), n);
    const bool bGood = !ferror(f);
    fclose(f);
    return bGood;
}

bool CopyFile(const std::string& akFrom, const std::string& akTo)
{
    std::string k;
    if (!ReadFile(akFrom, k))
        return false;
    FILE* f = fopen(akTo.c_str(), "wb");
    if (!f)
        return false;
    const bool bGood = fwrite(k.data(), 1, k.size(), f) == k.size();
    return !fclose(f) && bGood;
}

void SetTime(const std::string& akPath, long long aiTime)
{
    timeval k[2] = {};
    k[0].tv_sec = k[1].tv_sec = (time_t)aiTime;
    utimes(akPath.c_str(), k);
}

std::string Count(unsigned n) { return std::to_string(n) + (n == 1 ? " save" : " saves"); }

// ---- a sync ----

// Whether the computer answers, and what it calls itself.
bool Meet(Computer& c)
{
    const Answer a = Ask(c, std::string(), "GET", "/v1/info");
    if (a.iStatus != 200 || a.kBody.compare(0, 22, "viblivion-save-sync 1\n") != 0)
        return false;
    const size_t uiId = a.kBody.find("\nid "), uiName = a.kBody.find("\nname ");
    if (uiId == std::string::npos || uiName == std::string::npos)
        return false;
    c.kId = a.kBody.substr(uiId + 4, 32);
    c.kName = a.kBody.substr(uiName + 6, a.kBody.find('\n', uiName + 6) - uiName - 6);
    return IsHex(c.kId);
}

// Asks the computer until its player allows this device. Returns why not, or nothing.
std::string Pair(const Computer& c, const std::string& akKey, const std::string& akDevice)
{
    const std::string kHeader = "X-Device-Name: " + Encode(akDevice) + "\r\n";
    const auto kUntil = Clock::now() + std::chrono::minutes(2);
    int iLost = 0;
    while (Clock::now() < kUntil)
    {
        const Answer a = Ask(c, akKey, "POST", "/v1/pair", kHeader);
        if (a.iStatus == 200)
            return std::string();
        if (a.iStatus == 403)
            return c.kName + " didn't allow it";
        if (a.iStatus != 202 && ++iLost > 3)
            return "Lost " + c.kName;
        if (a.iStatus == 202 && a.kBody.size() > 12)
            Say("Allow it on " + c.kName + " (code " + a.kBody.substr(8, 4) + ")");
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    return c.kName + " didn't answer";
}

std::string Sync(const std::string& akDevice)
{
    Say("Looking for your computer...");
    Settings kSettings = LoadSettings();
    std::vector<Computer> kFound;
    if (!kSettings.kServer.empty())
    {
        Computer c;
        const size_t uiColon = kSettings.kServer.find(':');
        c.kHost = kSettings.kServer.substr(0, uiColon);
        c.iPort = uiColon == std::string::npos ? kUsualPort : atoi(kSettings.kServer.c_str() + uiColon + 1);
        kFound.push_back(c);
    }
    else
        kFound = Look();
    // The one that knows this device already, else the first that answers.
    Computer kComputer;
    for (Computer& c : kFound)
        if (Meet(c) &&
            (kComputer.kId.empty() || (kSettings.kKeys.count(c.kId) && !kSettings.kKeys.count(kComputer.kId))))
            kComputer = c;
    if (kComputer.kId.empty())
        return "Start ViblivionEverywhere on your computer, on this Wi-Fi";
    std::string& kKey = kSettings.kKeys[kComputer.kId];
    if (kKey.empty())
    {
        kKey = RandomHex();
        SaveSettings(kSettings);
    }
    std::string kWhy = Pair(kComputer, kKey, akDevice);
    if (!kWhy.empty())
        return kWhy;

    Say("Comparing saves...");
    const std::string kFolder = UserFolder() + "/My Games/Oblivion/Saves";
    std::string kLost = "Lost " + kComputer.kName + ". Try again";
    MakeFolders(kFolder);
    Saves kHere = ListHere(kFolder);
    // One the game has just written may not be all there yet.
    for (const auto& f : kHere)
        if (f.second.iTime + 3 > (long long)time(nullptr))
        {
            std::this_thread::sleep_for(std::chrono::seconds(3));
            kHere = ListHere(kFolder);
            break;
        }
    const Answer kList = Ask(kComputer, kKey, "GET", "/v1/saves");
    if (kList.iStatus != 200)
        return kLost;
    const Saves kThere = ReadList(kList.kBody);
    std::vector<std::string> kGet, kPut;
    Compare(kThere, kHere, kGet);
    Compare(kHere, kThere, kPut);

    char acStamp[32];
    const time_t uiNow = time(nullptr);
    struct tm kNow;
    strftime(acStamp, sizeof(acStamp), "%Y-%m-%d %H-%M-%S", localtime_r(&uiNow, &kNow));
    const std::string kBackup = UserFolder() + "/SaveSyncBackup/" + acStamp;
    std::set<std::string> kGot, kSent, kFailed;
    size_t uiDone = 0;
    const size_t uiAll = kGet.size() + kPut.size();
    auto Progress = [&] { Say("Syncing... " + std::to_string(++uiDone) + " of " + std::to_string(uiAll)); };

    // All of a save's files come in beside the others, then take their names together.
    std::map<std::string, std::vector<std::string>> kGroups;
    for (const std::string& k : kGet)
        kGroups[Stem(k)].push_back(k);
    for (const auto& g : kGroups)
    {
        bool bGood = true;
        for (const std::string& k : g.second)
        {
            Progress();
            const std::string kPart = kFolder + "/." + k + ".part";
            FILE* f = fopen(kPart.c_str(), "wb");
            const Answer a =
                f ? Ask(kComputer, kKey, "GET", "/v1/saves/" + Encode(k), std::string(), std::string(), f) : Answer();
            const bool bWritten = f && !fclose(f);
            SetTime(kPart, kThere.at(k).iTime);
            if (a.iStatus != 200 || !bWritten)
            {
                bGood = false;
                if (f && !a.iStatus && !Meet(kComputer))
                {
                    for (const std::string& o : g.second)
                        remove((kFolder + "/." + o + ".part").c_str());
                    return kLost;
                }
            }
        }
        for (const std::string& k : g.second)
        {
            const std::string kPart = kFolder + "/." + k + ".part", kTo = kFolder + "/" + k;
            SaveFile kOld;
            if (bGood && Look(kTo, kOld))
            {
                MakeFolders(kBackup);
                const auto iListed = kHere.find(k);
                // Written by the game since the list was made? Then it is the newer one: the next sync sees to it.
                bGood = (iListed != kHere.end() && iListed->second.iTime == kOld.iTime &&
                         iListed->second.iSize == kOld.iSize) &&
                        CopyFile(kTo, kBackup + "/" + k);
            }
            bGood = bGood && !rename(kPart.c_str(), kTo.c_str());
            if (bGood)
                g_bArrived = true;
            else
                remove(kPart.c_str());
        }
        (bGood ? kGot : kFailed).insert(g.first);
    }
    for (const std::string& k : kPut)
    {
        Progress();
        std::string kData;
        SaveFile kNow2;
        const SaveFile& kListed = kHere.at(k);
        const bool bRead = ReadFile(kFolder + "/" + k, kData) && Look(kFolder + "/" + k, kNow2) &&
                           kNow2.iTime == kListed.iTime && (long long)kData.size() == kListed.iSize;
        const Answer a = bRead ? Ask(kComputer, kKey, "PUT", "/v1/saves/" + Encode(k),
                                     "X-Save-Time: " + std::to_string(kListed.iTime) + "\r\n", kData)
                               : Answer{1, std::string()};
        if (!a.iStatus)
            return kLost;
        (a.iStatus == 200 ? kSent : kFailed).insert(Stem(k));
    }
    Ask(kComputer, kKey, "POST", "/v1/done", std::string(),
        std::to_string(kGot.size()) + " " + std::to_string(kSent.size()));
    std::string k = kGot.empty() && kSent.empty() ? std::string("Saves are already the same")
                    : kSent.empty()               ? Count((unsigned)kGot.size()) + " received"
                    : kGot.empty()
                        ? Count((unsigned)kSent.size()) + " sent"
                        : std::to_string(kGot.size()) + " received, " + std::to_string(kSent.size()) + " sent";
    if (!kFailed.empty())
        k = Count((unsigned)kFailed.size()) + " couldn't be synced";
    return k;
}
}  // namespace

namespace port
{
void SaveSyncOffer(bool abOffer) { g_bOffered = abOffer; }
bool SaveSyncOffered() { return g_bOffered; }

std::string SaveSyncLabel()
{
    std::lock_guard<std::mutex> l(g_kLock);
    if (Clock::now() >= g_kLabelEnds)
        g_kLabel.clear();
    return g_kLabel.empty() ? kLabel : g_kLabel;
}

void SaveSyncPress(const std::string& akDevice)
{
    if (g_bRunning.exchange(true))
        return;
    std::thread([akDevice] {
        const std::string k = Sync(akDevice);
        Say(k, true);
        g_bRunning = false;
    }).detach();
}

bool SaveSyncArrived() { return g_bArrived && !g_bRunning; }
void SaveSyncListed() { g_bArrived = false; }
}  // namespace port
