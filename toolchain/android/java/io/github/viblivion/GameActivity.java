package io.github.viblivion;

import android.os.Bundle;
import android.os.Process;
import android.view.KeyEvent;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;

/** The game: SDL's activity, running libmain.so's SDL_main, with the touch controls over it. */
public class GameActivity extends SDLActivity {
    private TouchControls mControls;

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL2", "main"};
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mBrokenLibraries || mLayout == null) {
            return;   // SDLActivity shows why
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        mControls = new TouchControls(this);
        mLayout.addView(mControls, new android.widget.RelativeLayout.LayoutParams(-1, -1));
    }

    @Override
    protected void onPause() {
        if (mControls != null) {
            mControls.releaseAll();
        }
        super.onPause();
    }

    /** Android's Back: the game menus' Back, and in play the pause menu. A controller's own keys go to SDL. */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (mControls != null && event.getKeyCode() == KeyEvent.KEYCODE_BACK && TouchControls.isSystemKey(event)) {
            if (event.getRepeatCount() == 0) {
                mControls.back(event.getAction() == KeyEvent.ACTION_DOWN);
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        Process.killProcess(Process.myPid());   // the engine's globals are good for one run
    }
}
