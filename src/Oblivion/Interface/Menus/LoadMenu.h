// File src: OR PDB (W:/Altar/Oblivion/Sources/Oblivion/Interface/Menus/LoadMenu.h).
#ifndef OBLIVION_LOADMENU_H
#define OBLIVION_LOADMENU_H

#include "Oblivion/Interface/Interface.h"
#include "Oblivion/Interface/Menu.h"
#include "TESShared/BSSimpleList.h"
#include "TESShared/BSString.h"
#include "Types.h"
class BSFile;
class SaveGameFile;

class BSFile;

// Type location src: OR PDB.
// CLASS LoadgameMenu. Name src: EXE
class LoadgameMenu : public Menu
{
public:
    // Enum src: OR PDB.
    // Type location src: OR PDB.
    enum enumIDs
    {
        eExitButton = 1,
        eFocus = 2,
        eScrollBar = 3,
        eScrollMarker = 4,
        eLoadList = 5,
        eLoadPicture = 6,
        eLoadText = 7,
        eNewSaveGame = 8,
        eLoadListPane = 9,
        eFirstSave = 101,
    };
    // FUNCTION PC1.2.1 0x005AE450 XB1.2.1 ? PC1.2 0x005AE3A0 PC1.1 0x005A0510 PC1.0 0x005A06F0 XB1.0 ?.
    LoadgameMenu();
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE6B0 XB1.2.1 0x8231E848 PC1.2 0x005AE600 PC1.1 0x005A09B0 PC1.0 0x005A0B90 XB1.0 ?.
    virtual SInt32 GetClass();
    // FUNCTION PC1.2.1 0x005AE4F0 XB1.2.1 ? PC1.2 0x005AE440 PC1.1 0x005A05A0 PC1.0 0x005A0780 XB1.0 ?.
    virtual ~LoadgameMenu();
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE140 XB1.2.1 0x8231ED70 PC1.2 0x005AE090 PC1.1 0x0059FFE0 PC1.0 0x0059FFA0 XB1.0 ?.
    virtual void DoDownClick(SInt32 id, Tile* tile);
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE220 XB1.2.1 0x8231F6A8 PC1.2 0x005AE170 PC1.1 0x005A00C0 PC1.0 0x005A0080 XB1.0 ?.
    virtual void DoLeave(SInt32 id, Tile* tile);
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AEDF0 XB1.2.1 0x8231F730 PC1.2 0x005AED40 PC1.1 0x005A0D60 PC1.0 0x005A0F40 XB1.0 ?.
    virtual bool DoGamepad(Interface::enumGamepadButtons aiButton, float afValue);
    // Message box callback of the delete question.
    // Whether the menu tile is in its second state.
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 0x0057D3F0 XB1.2.1 ? PC1.2 0x0057D320 PC1.1 0x00570220 PC1.0 0x00570420 XB1.0 ?.
    bool CanExit();
    // Message box callback of the load question.
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE190 XB1.2.1 0x8231F070 PC1.2 0x005AE0E0 PC1.1 0x005A0030 PC1.0 0x0059FFF0 XB1.0 ?.
    static void ConfirmLoadGame();
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE080 XB1.2.1 0x8231EC70 PC1.2 0x005ADFD0 PC1.1 0x005A0100 PC1.0 0x005A02E0 XB1.0 ?.
    static void Close();
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE240 XB1.2.1 0x8231FBA0 PC1.2 0x005AE190 PC1.1 0x005A01C0 PC1.0 0x005A03A0 XB1.0 ?.
    void UpdatePictureText(SInt32 iNumb);
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE430 XB1.2.1 ? PC1.2 0x005AE380 PC1.1 0x005A00E0 PC1.0 0x005A02C0 XB1.0 ?.
    static void ClearSaveFile();
    // Rebuilds the save list.
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE980 XB1.2.1 0x8231FE40 PC1.2 0x005AE8D0 PC1.1 0x005A08C0 PC1.0 0x005A0AA0 XB1.0 ?.
    void UpdateList();
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE6D0 XB1.2.1 0x8231F8D0 PC1.2 0x005AE620 PC1.1 0x005A0600 PC1.0 0x005A07E0 XB1.0 ?.
    Tile* AddSaveGame(char* apName, SInt32 aiIndex, BSFile* apFile, SInt32 saves);
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AEED0 XB1.2.1 0x8231EDF8 PC1.2 0x005AEE20 PC1.1 0x005A0E40 PC1.0 0x005A1020 XB1.0 ?.
    virtual void DoClick(SInt32 aiID, Tile* apTarget);
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AE560 XB1.2.1 0x8231F420 PC1.2 0x005AE4B0 PC1.1 0x005A03E0 PC1.0 0x005A05C0 XB1.0 ?.
    virtual void DoEnter(SInt32 aiID, Tile* apTarget);

private:
    Tile* pExitButton; // 28. Name src: OR PDB
    Tile* pFocus; // 2C. Name src: OR PDB
    Tile* pLastFocus; // 30. Name src: OR PDB
    Tile* pScrollBar; // 34. Name src: OR PDB
    Tile* pScrollMarker; // 38. Name src: OR PDB
    Tile* pLoadList; // 3C. Name src: OR PDB
    Tile* pLoadPicture; // 40. Name src: OR PDB
    Tile* pLoadText; // 44. Name src: OR PDB
    Tile* pLoadListPane; // 48. Name src: OR PDB
    BSFile* pSavedFile; // 4C. Name src: OR PDB
    float fScrollOffset; // 50. Name src: OR PDB
    BSSimpleList<SaveGameFile*>* pSaveFileList; // 54. Name src: OR PDB
    Tile* pDeletingItem; // 58. Name src: OR PDB
    BSStringT<char> pSaveFocusName; // 5C. Name src: OR PDB
    bool bBusy; // 64. Name src: OR PDB
public:
    UInt8 pad65[0x3]; // 65. Name src: inferred
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 F0x005D2C60 XB1.2.1 ? PC1.2 F0x005ADF40 PC1.1 F0x0059FF50 PC1.0 F0x005C39F0 XB1.0 ?.
    virtual void AttachTileByID(SInt32 id, Tile* tile);
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 F0x005D2D80 XB1.2.1 ? PC1.2 F0x005D2B50 PC1.1 F0x005C3610 PC1.0 0x005A00A0 XB1.0 ?.
    virtual void DoStillDown(SInt32 id, Tile* tile);
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 F0x005D2F90 XB1.2.1 ? PC1.2 F0x005D2D60 PC1.1 F0x005C3830 PC1.0 F0x005C3A80 XB1.0 ?.
    virtual void DoWheelMove(SInt32 aiID, Tile* apTarget);
    // Name & args src: OR PDB.
    // FUNCTION PC1.2.1 0x005AEA60 XB1.2.1 0x8231E8C0 PC1.2 0x005AE9B0 PC1.1 0x005A09D0 PC1.0 0x005A0BB0 XB1.0 ?.
    static Tile* Create(bool abForceReload);
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 0x005AECA0 XB1.2.1 0x8231F178 PC1.2 0x005AEBF0 PC1.1 0x005A0C10 PC1.0 0x005A0DF0 XB1.0 ?.
    static void ConfirmDeleteGame();
#ifdef VIBLIVION_SAVE_SYNC
    // Sync saves brought in saves: shows them in whichever menu lists them. False: not now (a question about a save is
    // open, or one is loading), ask again.
    static bool RefreshSaves();
#endif
#ifdef XENON
    // Rebuilds the list after a storage-device change. Name src: OR PDB
    // Name src: OR PDB.
    // FUNCTION PC1.2.1 - XB1.2.1 0x8231F6E8 PC1.2 - PC1.1 - PC1.0 - XB1.0 ?.
    virtual void DoIdle();
    // Storage-request callbacks: rebuild the list once the player signed in / the device is picked.
    // Name src: inferred.
    // FUNCTION PC1.2.1 - XB1.2.1 0x8231E7A8 PC1.2 - PC1.1 - PC1.0 - XB1.0 ?.
    static void OnSignedIn();
    // Name src: inferred.
    // FUNCTION PC1.2.1 - XB1.2.1 0x8231E7F0 PC1.2 - PC1.1 - PC1.0 - XB1.0 ?.
    static void OnDeviceSelected();
#endif
};

// Name src: OR PDB.
// FUNCTION PC1.2.1 0x005AE6B0 XB1.2.1 0x8231E848 PC1.2 0x005AE600 PC1.1 0x005A09B0 PC1.0 0x005A0B90 XB1.0 ?.
// FUNCTION PC1.2.1 0x005AE4E0 XB1.2.1 0x8231FFE0 PC1.2 0x005AE430 PC1.1 0x005A0590 PC1.0 0x005A0770 XB1.0 ?.
inline SInt32 LoadgameMenu::GetClass()
{
    return 0x40E;
}

#endif
