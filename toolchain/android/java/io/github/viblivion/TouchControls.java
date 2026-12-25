package io.github.viblivion;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Paint;
import android.graphics.RectF;
import android.hardware.input.InputManager;
import android.os.Build;
import android.provider.Settings;
import android.view.Choreographer;
import android.view.DisplayCutout;
import android.view.HapticFeedbackConstants;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import java.nio.charset.StandardCharsets;

/**
 * On-screen touch controls, the iOS port's (src/Port/iOS/TouchControls.mm): a floating left stick on the left, drag to
 * look on the right, and an Xbox pad's buttons, driving a virtual game controller (src/Port/Android/AndroidPort.cpp).
 * They show in play while no controller is connected; menus get a Back button and the switch that turns them off, and
 * every other touch there goes to the game. Menus about saves also get Sync saves, with a controller too.
 */
final class TouchControls extends View implements Choreographer.FrameCallback, InputManager.InputDeviceListener {
    static native void nativeButton(int button, boolean down);
    static native void nativeAxis(int axis, int value);
    static native void nativeWantPad(boolean wanted);
    static native boolean nativePadReady();
    static native boolean nativeMenuMode();
    static native byte[] nativeSyncLabel();   // null: no such button now
    static native void nativeSync(byte[] device);

    // SDL_GameControllerButton and SDL_GameControllerAxis.
    private static final int A = 0, B = 1, X = 2, Y = 3, VIEW = 4, MENU = 6, LS = 7, RS = 8, LB = 9, RB = 10, UP = 11,
            DOWN = 12, LEFT = 13, RIGHT = 14;
    private static final int LEFT_X = 0, LEFT_Y = 1, RIGHT_X = 2, RIGHT_Y = 3, LT = 4, RT = 5;
    private static final int NONE = -1;
    private static final float STICK_RADIUS = 64;   // dp, as every size here
    private static final String ENABLED = "TouchControls";

    private static final class Control {
        final int id;
        final boolean trigger, pill;
        final String label;
        final RectF frame = new RectF();
        int pointer = NONE;

        Control(int id, String label, boolean pill, boolean trigger) {
            this.id = id;
            this.label = label;
            this.pill = pill;
            this.trigger = trigger;
        }
    }

    private final Control[] mControls = {
        new Control(A, "A", false, false), new Control(B, "B", false, false), new Control(X, "X", false, false),
        new Control(Y, "Y", false, false), new Control(LB, "LB", true, false), new Control(RB, "RB", true, false),
        new Control(LT, "LT", true, true), new Control(RT, "RT", true, true), new Control(VIEW, "View", true, false),
        new Control(MENU, "Menu", true, false), new Control(LS, "LS", false, false), new Control(RS, "RS", false, false),
        new Control(UP, "\u25B2", false, false), new Control(DOWN, "\u25BC", false, false),
        new Control(LEFT, "\u25C0", false, false), new Control(RIGHT, "\u25B6", false, false),
    };
    private final Control mBack = new Control(B, "Back", true, false);
    private final RectF mToggle = new RectF();
    private int mTogglePointer = NONE;
    private final RectF mSync = new RectF();
    private int mSyncPointer = NONE;
    private String mSyncLabel;   // null: hidden
    private float mSyncRight, mSyncTop;

    private final float mDp;
    private final Paint mPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final SharedPreferences mPrefs;
    private final InputManager mInput;
    private boolean mEnabled, mPadConnected, mMenu = true, mReady;
    private int mBackKey = NONE;   // what Android's Back holds down

    private int mStickPointer = NONE, mLookPointer = NONE;
    private float mBaseX, mBaseY, mStickX, mStickY;
    private float mLookX, mLookY, mMovedX, mMovedY;   // where the look finger was, and how far it went since the last frame
    private long mLastFrame;

    TouchControls(Context context) {
        super(context);
        mDp = getResources().getDisplayMetrics().density;
        mPrefs = context.getSharedPreferences("controls", Context.MODE_PRIVATE);
        mEnabled = mPrefs.getBoolean(ENABLED, true);
        mInput = (InputManager) context.getSystemService(Context.INPUT_SERVICE);
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        mInput.registerInputDeviceListener(this, null);
        findPads();
        Choreographer.getInstance().postFrameCallback(this);
    }

    @Override
    protected void onDetachedFromWindow() {
        Choreographer.getInstance().removeFrameCallback(this);
        mInput.unregisterInputDeviceListener(this);
        super.onDetachedFromWindow();
    }

    // ---- controllers

    @Override public void onInputDeviceAdded(int id) { findPads(); }
    @Override public void onInputDeviceRemoved(int id) { findPads(); }
    @Override public void onInputDeviceChanged(int id) { findPads(); }

    /** A game controller has buttons and a stick; fingerprint readers and remotes that claim one of the two don't count. */
    private static boolean isPad(InputDevice device) {
        return device != null && !device.isVirtual() && device.supportsSource(InputDevice.SOURCE_GAMEPAD)
            && device.supportsSource(InputDevice.SOURCE_JOYSTICK) && device.getMotionRange(MotionEvent.AXIS_X) != null;
    }

    static boolean isSystemKey(KeyEvent event) {
        return !isPad(event.getDevice());
    }

    private void findPads() {
        boolean pad = false;
        for (int id : InputDevice.getDeviceIds()) {
            pad |= isPad(InputDevice.getDevice(id));
        }
        mPadConnected = pad;
        update();
    }

    private void update() {
        nativeWantPad(mEnabled && !mPadConnected);
        if (!playing()) {
            releasePlay();
        }
        if (!inMenu() || !mReady) {
            release(mBack);
        }
        invalidate();
    }

    private boolean playing() { return mReady && !mMenu; }
    private boolean inMenu() { return !mPadConnected && mMenu; }

    /** Android's Back button or gesture. */
    void back(boolean down) {
        if (down && mBackKey == NONE && mReady) {
            mBackKey = mMenu ? B : MENU;
            nativeButton(mBackKey, true);
        } else if (!down && mBackKey != NONE) {
            nativeButton(mBackKey, false);
            mBackKey = NONE;
        }
    }

    // ---- each frame

    @Override
    public void doFrame(long now) {
        Choreographer.getInstance().postFrameCallback(this);
        boolean menu = nativeMenuMode(), ready = nativePadReady();
        if (menu != mMenu || ready != mReady) {
            mMenu = menu;
            mReady = ready;
            update();
        }
        byte[] text = menu ? nativeSyncLabel() : null;
        String label = text == null ? null : new String(text, StandardCharsets.UTF_8);
        if (label == null ? mSyncLabel != null : !label.equals(mSyncLabel)) {
            mSyncLabel = label;
            placeSync();
        }
        if (mLookPointer != NONE && mLastFrame != 0) {
            // Finger speed as the right stick: 12 dp in a 60th of a second is full deflection.
            float scale = 1e9f / 60 / Math.max(1, now - mLastFrame) / (12 * mDp);
            nativeAxis(RIGHT_X, axis(mMovedX * scale));
            nativeAxis(RIGHT_Y, axis(mMovedY * scale));
            mMovedX = mMovedY = 0;
        }
        mLastFrame = now;
    }

    private static int axis(float f) {
        return Math.round(Math.max(-1, Math.min(1, f)) * 32767);
    }

    // ---- touches

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int i = event.getActionIndex();
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                return down(event.getPointerId(i), event.getX(i), event.getY(i));
            case MotionEvent.ACTION_MOVE:
                for (int p = 0; p < event.getPointerCount(); p++) {
                    move(event.getPointerId(p), event.getX(p), event.getY(p));
                }
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                up(event.getPointerId(i), event.getX(i), event.getY(i));
                return true;
            case MotionEvent.ACTION_CANCEL:
                releaseAll();
                return true;
            default:
                return true;
        }
    }

    /** False for a first finger that isn't on a control: Android then gives the whole touch to the game's view. */
    private boolean down(int pointer, float x, float y) {
        if (!playing()) {
            if (mSyncLabel != null && hit(mSync, x, y)) {
                mSyncPointer = pointer;
                invalidate();
                return true;
            }
            if (inMenu() && hit(mToggle, x, y)) {
                mTogglePointer = pointer;
                return true;
            }
            if (inMenu() && mReady && hit(mBack.frame, x, y)) {
                press(mBack, pointer);
                return true;
            }
            return false;
        }
        for (Control c : mControls) {
            if (c.pointer == NONE && hit(c.frame, x, y)) {
                press(c, pointer);
                return true;
            }
        }
        if (x < getWidth() * 0.45f && mStickPointer == NONE) {
            mStickPointer = pointer;
            mBaseX = mStickX = x;
            mBaseY = mStickY = y;
            invalidate();
        } else if (mLookPointer == NONE) {
            mLookPointer = pointer;
            mLookX = x;
            mLookY = y;
            mMovedX = mMovedY = 0;
        }
        return true;
    }

    private void move(int pointer, float x, float y) {
        if (pointer == mStickPointer) {
            float radius = STICK_RADIUS * mDp, dx = x - mBaseX, dy = y - mBaseY, length = (float) Math.hypot(dx, dy);
            if (length > radius) {   // the base follows a finger that runs past the rim
                mBaseX = x - dx / length * radius;
                mBaseY = y - dy / length * radius;
            }
            mStickX = x;
            mStickY = y;
            nativeAxis(LEFT_X, axis((x - mBaseX) / radius));
            nativeAxis(LEFT_Y, axis((y - mBaseY) / radius));
            invalidate();
        } else if (pointer == mLookPointer) {
            mMovedX += x - mLookX;
            mMovedY += y - mLookY;
            mLookX = x;
            mLookY = y;
        }
    }

    private void up(int pointer, float x, float y) {
        if (pointer == mTogglePointer) {
            mTogglePointer = NONE;
            if (inMenu() && hit(mToggle, x, y)) {
                mEnabled = !mEnabled;
                mPrefs.edit().putBoolean(ENABLED, mEnabled).apply();
                update();
            }
        } else if (pointer == mSyncPointer) {
            mSyncPointer = NONE;
            invalidate();
            if (mSyncLabel != null && hit(mSync, x, y)) {
                nativeSync(deviceName().getBytes(StandardCharsets.UTF_8));
            }
        } else if (pointer == mStickPointer) {
            releaseStick();
        } else if (pointer == mLookPointer) {
            releaseLook();
        } else if (pointer == mBack.pointer) {
            release(mBack);
        } else {
            for (Control c : mControls) {
                if (c.pointer == pointer) {
                    release(c);
                }
            }
        }
    }

    /** The name its owner gave the device, for the question on the computer. */
    private String deviceName() {
        String name = Settings.Global.getString(getContext().getContentResolver(), Settings.Global.DEVICE_NAME);
        return name == null || name.isEmpty() ? Build.MODEL : name;
    }

    private boolean hit(RectF frame, float x, float y) {
        float slack = 4 * mDp;
        return x >= frame.left - slack && x <= frame.right + slack && y >= frame.top - slack && y <= frame.bottom + slack;
    }

    private void press(Control c, int pointer) {
        c.pointer = pointer;
        send(c, true);
        performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
        invalidate();
    }

    private void release(Control c) {
        if (c.pointer != NONE) {
            c.pointer = NONE;
            send(c, false);
            invalidate();
        }
    }

    private static void send(Control c, boolean down) {
        if (c.trigger) {
            nativeAxis(c.id, down ? 32767 : 0);
        } else {
            nativeButton(c.id, down);
        }
    }

    private void releaseStick() {
        mStickPointer = NONE;
        nativeAxis(LEFT_X, 0);
        nativeAxis(LEFT_Y, 0);
        place();   // back to where it rests
    }

    private void releaseLook() {
        mLookPointer = NONE;
        nativeAxis(RIGHT_X, 0);
        nativeAxis(RIGHT_Y, 0);
    }

    /** The controls hide (a menu opened, often by a finger still on Menu): the pad lets go of what they held. */
    private void releasePlay() {
        for (Control c : mControls) {
            release(c);
        }
        if (mStickPointer != NONE) {
            releaseStick();
        }
        if (mLookPointer != NONE) {
            releaseLook();
        }
    }

    void releaseAll() {
        releasePlay();
        release(mBack);
        mTogglePointer = NONE;
        mSyncPointer = NONE;
        back(false);
    }

    // ---- layout and drawing

    @Override
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        place();
    }

    @Override
    public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        post(this::place);
        return super.onApplyWindowInsets(insets);
    }

    private void place() {
        float left = 0, top = 0, right = 0, bottom = 0;
        WindowInsets insets = getRootWindowInsets();
        if (insets != null) {   // the camera's cutout; the bars are hidden
            if (Build.VERSION.SDK_INT >= 30) {
                Insets cutout = insets.getInsets(WindowInsets.Type.displayCutout());
                left = cutout.left;
                top = cutout.top;
                right = cutout.right;
                bottom = cutout.bottom;
            } else {
                DisplayCutout cutout = insets.getDisplayCutout();
                if (cutout != null) {
                    left = cutout.getSafeInsetLeft();
                    top = cutout.getSafeInsetTop();
                    right = cutout.getSafeInsetRight();
                    bottom = cutout.getSafeInsetBottom();
                }
            }
        }
        float d = mDp, x0 = left / d, y0 = top / d;
        float w = (getWidth() - left - right) / d, h = (getHeight() - top - bottom) / d;
        float r = 30, s = 62, faceX = x0 + w - 24 - r - s, faceY = y0 + h - 24 - r - s;
        circle(0, faceX, faceY + s, r);
        circle(1, faceX + s, faceY, r);
        circle(2, faceX - s, faceY, r);
        circle(3, faceX, faceY - s, r);
        float pw = 84, ph = 40;
        pill(mControls[4].frame, x0 + 16, y0 + 16 + ph + 10, pw, ph);
        pill(mControls[5].frame, x0 + w - 16 - pw, y0 + 16 + ph + 10, pw, ph);
        pill(mControls[6].frame, x0 + 16, y0 + 16, pw, ph);
        pill(mControls[7].frame, x0 + w - 16 - pw, y0 + 16, pw, ph);
        pill(mControls[8].frame, x0 + w / 2 - 8 - 72, y0 + 12, 72, 32);
        pill(mControls[9].frame, x0 + w / 2 + 8, y0 + 12, 72, 32);
        circle(10, x0 + 16 + pw + 40, y0 + 16 + ph + 5, 24);
        circle(11, faceX - s - r - 40, faceY + s + 6, 24);
        float padX = x0 + 16 + 30 + 40, padY = y0 + h * 0.5f, step = 38, pr = 20;
        circle(12, padX, padY - step, pr);
        circle(13, padX, padY + step, pr);
        circle(14, padX - step, padY, pr);
        circle(15, padX + step, padY, pr);
        pill(mBack.frame, x0 + 16, y0 + 12, 96, 36);
        pill(mToggle, x0 + w - 16 - 180, y0 + 12, 180, 36);
        mSyncRight = (x0 + w - 16) * d;
        mSyncTop = (y0 + 56) * d;
        placeSync();
        if (mStickPointer == NONE) {
            mBaseX = mStickX = (x0 + 40 + STICK_RADIUS * 2.2f) * d;   // a hint of where it goes
            mBaseY = mStickY = (y0 + h - 40 - STICK_RADIUS) * d;
        }
        invalidate();
    }

    /** Under the switch, as wide as its text. */
    private void placeSync() {
        if (mSyncLabel != null) {
            mPaint.setFakeBoldText(true);
            mPaint.setTextSize(15 * mDp);
            mSync.set(mSyncRight - mPaint.measureText(mSyncLabel) - 32 * mDp, mSyncTop, mSyncRight, mSyncTop + 36 * mDp);
        }
        invalidate();
    }

    private void circle(int i, float x, float y, float r) {
        mControls[i].frame.set((x - r) * mDp, (y - r) * mDp, (x + r) * mDp, (y + r) * mDp);
    }

    private void pill(RectF frame, float x, float y, float w, float h) {
        frame.set(x * mDp, y * mDp, (x + w) * mDp, (y + h) * mDp);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (playing()) {
            for (Control c : mControls) {
                draw(canvas, c.frame, c.label, c.pointer != NONE, 0.35f);
            }
            boolean held = mStickPointer != NONE;
            float r = STICK_RADIUS * mDp, k = 28 * mDp;
            draw(canvas, new RectF(mBaseX - r, mBaseY - r, mBaseX + r, mBaseY + r), null, false, held ? 0.35f : 0.18f);
            draw(canvas, new RectF(mStickX - k, mStickY - k, mStickX + k, mStickY + k), null, held, 0.35f);
        } else if (inMenu()) {
            if (mReady) {
                draw(canvas, mBack.frame, mBack.label, mBack.pointer != NONE, 0.6f);
            }
            draw(canvas, mToggle, mEnabled ? "Touch controls: On" : "Touch controls: Off", mTogglePointer != NONE, 0.6f);
        }
        if (!playing() && mSyncLabel != null) {
            draw(canvas, mSync, mSyncLabel, mSyncPointer != NONE, 0.6f);
        }
    }

    private void draw(Canvas canvas, RectF frame, String label, boolean down, float alpha) {
        float r = frame.height() / 2;
        mPaint.setStyle(Paint.Style.FILL);
        mPaint.setColor(down ? Color.argb(0.45f, 0.9f, 0.9f, 0.9f) : Color.argb(alpha, 0.1f, 0.1f, 0.1f));
        canvas.drawRoundRect(frame, r, r, mPaint);
        mPaint.setStyle(Paint.Style.STROKE);
        mPaint.setStrokeWidth(1.5f * mDp);
        mPaint.setColor(Color.argb(0.45f, 1, 1, 1));
        canvas.drawRoundRect(frame, r, r, mPaint);
        if (label != null) {
            mPaint.setStyle(Paint.Style.FILL);
            mPaint.setColor(Color.argb(0.8f, 1, 1, 1));
            mPaint.setTextAlign(Paint.Align.CENTER);
            mPaint.setFakeBoldText(true);
            mPaint.setTextSize((frame.height() > 50 * mDp ? 22 : 15) * mDp);
            canvas.drawText(label, frame.centerX(), frame.centerY() - (mPaint.ascent() + mPaint.descent()) / 2, mPaint);
        }
    }
}
