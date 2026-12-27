// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
//
// The camera app of the Q10's square screen. The sensor lies across the phone, so a 4:3 picture is as
// wide as the screen and leaves a quarter of its height for the controls; 1:1 fills the screen.
// Also answers other apps that ask for a photo or a video (IMAGE_CAPTURE, VIDEO_CAPTURE).
package org.q10.camera;

import android.Manifest;
import android.app.Activity;
import android.app.KeyguardManager;
import android.content.ContentResolver;
import android.content.ContentUris;
import android.content.ContentValues;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.graphics.SurfaceTexture;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureFailure;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.OutputConfiguration;
import android.hardware.camera2.params.SessionConfiguration;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.graphics.ImageFormat;
import android.media.Image;
import android.media.ImageReader;
import android.media.MediaActionSound;
import android.media.MediaRecorder;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.provider.MediaStore;
import android.util.Log;
import android.util.Range;
import android.util.Size;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.OrientationEventListener;
import android.view.ScaleGestureDetector;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;

public final class MainActivity extends Activity implements TextureView.SurfaceTextureListener {
    private static final String TAG = "Q10Camera";
    private static final int[] TIMERS = {0, 3, 10};
    private static final int BLUE = 0xFF2E9BFF;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private HandlerThread thread;
    private Handler bg;
    private SharedPreferences prefs;

    // Screen
    private FrameLayout root, bar;
    private TextureView view;
    private ImageView review;
    private View black;
    private Shutter shutter;
    private Icon gallery, flip;
    private LinearLayout modes;
    private TextView photoTab, videoTab, ratioChip, timerChip, message, count, clock, zoomText;
    private float unit = 1;

    // What is chosen
    private boolean video, front, square, recording, busy, resumed, asked;
    private int timer, rotation, counting;
    private float zoom = 1, maxZoom = 1;

    // Another app asked for a picture or a video
    private boolean forPhoto, forVideo;
    private Uri target;
    private byte[] pending;

    // Camera
    private CameraManager manager;
    private CameraDevice device;
    private CameraCaptureSession session;
    private CaptureRequest.Builder preview;
    private ImageReader reader;
    private Surface viewSurface;
    private Rect active;
    private int sensor, opening;
    private int shotRotation;
    private MediaRecorder recorder;
    private ParcelFileDescriptor file;
    private Uri videoUri, last;
    private boolean lastIsVideo;
    private long started;
    private final MediaActionSound sound = new MediaActionSound();
    private OrientationEventListener tilt;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        String a = String.valueOf(getIntent().getAction());
        forPhoto = a.startsWith(MediaStore.ACTION_IMAGE_CAPTURE);
        forVideo = a.equals(MediaStore.ACTION_VIDEO_CAPTURE);
        if (forPhoto || forVideo)
            target = getIntent().getParcelableExtra(MediaStore.EXTRA_OUTPUT);
        if (a.endsWith("_SECURE"))
            setShowWhenLocked(true);
        video = forVideo || a.equals(MediaStore.INTENT_ACTION_VIDEO_CAMERA);
        prefs = getSharedPreferences("camera", MODE_PRIVATE);
        square = prefs.getBoolean("square", false);
        timer = prefs.getInt("timer", 0);
        front = state != null && state.getBoolean("front");
        manager = getSystemService(CameraManager.class);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setDecorFitsSystemWindows(false);
        build();
        sound.load(MediaActionSound.SHUTTER_CLICK);
        tilt = new OrientationEventListener(this) {
            @Override
            public void onOrientationChanged(int deg) {
                if (deg == ORIENTATION_UNKNOWN)
                    return;
                int d = Math.abs(deg - rotation);
                if (Math.min(d, 360 - d) < 55)
                    return;                         // some play, so that it does not flip back and forth
                rotation = (deg + 45) / 90 * 90 % 360;
                turn();
            }
        };
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putBoolean("front", front);
    }

    // ----------------------------------------------------------------------------- the screen

    private int px(float v) {
        return Math.round(v * unit);
    }

    private void build() {
        unit = Math.min(getResources().getDisplayMetrics().widthPixels, 1440) / 720f;
        root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        view = new TextureView(this);
        view.setSurfaceTextureListener(this);
        root.addView(view, new FrameLayout.LayoutParams(px(720), px(540)));
        review = new ImageView(this);
        review.setScaleType(ImageView.ScaleType.FIT_CENTER);
        review.setBackgroundColor(Color.BLACK);
        review.setVisibility(View.GONE);
        root.addView(review, new FrameLayout.LayoutParams(px(720), px(540)));
        black = new View(this);
        black.setBackgroundColor(Color.BLACK);
        black.setAlpha(0);
        root.addView(black, new FrameLayout.LayoutParams(px(720), px(540)));

        // The bar at the bottom
        bar = new FrameLayout(this);
        root.addView(bar, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, px(180), Gravity.BOTTOM));
        shutter = new Shutter(this);
        shutter.setContentDescription("촬영");
        shutter.setOnClickListener(v -> press());
        bar.addView(shutter, new FrameLayout.LayoutParams(px(124), px(124), Gravity.CENTER));
        gallery = new Icon(this, Icon.GALLERY);
        gallery.setContentDescription("갤러리");
        gallery.setOnClickListener(v -> left());
        FrameLayout.LayoutParams l = new FrameLayout.LayoutParams(px(92), px(92), Gravity.CENTER_VERTICAL | Gravity.LEFT);
        l.leftMargin = px(60);
        bar.addView(gallery, l);
        flip = new Icon(this, Icon.SWITCH);
        flip.setContentDescription("전면/후면 전환");
        flip.setOnClickListener(v -> right());
        l = new FrameLayout.LayoutParams(px(92), px(92), Gravity.CENTER_VERTICAL | Gravity.RIGHT);
        l.rightMargin = px(60);
        bar.addView(flip, l);

        // Photo | video, on the lower edge of the picture
        modes = new LinearLayout(this);
        modes.setBackground(pill(0x8C000000));
        modes.setPadding(px(5), px(5), px(5), px(5));
        photoTab = tab("사진", false);
        videoTab = tab("동영상", true);
        modes.addView(photoTab);
        modes.addView(videoTab);
        l = wrap(Gravity.CENTER_HORIZONTAL | Gravity.BOTTOM);
        l.bottomMargin = px(194);
        root.addView(modes, l);
        modes.setVisibility(forPhoto || forVideo ? View.GONE : View.VISIBLE);

        ratioChip = chip(Gravity.TOP | Gravity.RIGHT);
        ratioChip.setOnClickListener(v -> {
            if (!idle())
                return;
            square = !square;
            prefs.edit().putBoolean("square", square).apply();
            restart();
        });
        timerChip = chip(Gravity.TOP | Gravity.LEFT);
        timerChip.setOnClickListener(v -> {
            if (!idle())
                return;
            timer = (timer + 1) % TIMERS.length;
            prefs.edit().putInt("timer", timer).apply();
            show();
        });
        clock = chip(Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        clock.setBackground(pill(0xE0E53935));
        clock.setVisibility(View.GONE);
        zoomText = chip(Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        zoomText.setVisibility(View.GONE);

        count = text(150, Color.WHITE);
        count.setShadowLayer(px(14), 0, 0, 0xAA000000);
        l = wrap(Gravity.CENTER_HORIZONTAL);
        l.topMargin = px(170);
        root.addView(count, l);
        message = text(27, Color.WHITE);
        message.setGravity(Gravity.CENTER);
        message.setPadding(px(30), px(18), px(30), px(18));
        message.setBackground(pill(0xB0000000));
        message.setVisibility(View.GONE);
        message.setOnClickListener(v -> {
            message.setVisibility(View.GONE);
            restart();
        });
        l = wrap(Gravity.CENTER_HORIZONTAL);
        l.topMargin = px(220);
        root.addView(message, l);

        ScaleGestureDetector pinch = new ScaleGestureDetector(this, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
            @Override
            public boolean onScale(ScaleGestureDetector d) {
                zoom = Math.max(1, Math.min(maxZoom, zoom * d.getScaleFactor()));
                zoomed();
                return true;
            }
        });
        view.setOnTouchListener((v, e) -> {
            pinch.onTouchEvent(e);
            return true;
        });
        setContentView(root);
        show();
    }

    private GradientDrawable pill(int color) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(color);
        g.setCornerRadius(px(40));
        return g;
    }

    private FrameLayout.LayoutParams wrap(int gravity) {
        return new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, gravity);
    }

    private TextView text(float size, int color) {
        TextView t = new TextView(this);
        t.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(size));
        t.setTextColor(color);
        t.setIncludeFontPadding(false);
        return t;
    }

    private TextView tab(String s, boolean v) {
        TextView t = text(26, Color.WHITE);
        t.setText(s);
        t.setPadding(px(28), px(13), px(28), px(13));
        t.setFocusable(true);
        t.setOnClickListener(x -> {
            if (video == v || !idle())
                return;
            video = v;
            restart();
        });
        return t;
    }

    private TextView chip(int gravity) {
        TextView t = text(25, Color.WHITE);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setBackground(pill(0x8C000000));
        t.setPadding(px(22), px(14), px(22), px(14));
        t.setFocusable(true);
        FrameLayout.LayoutParams l = wrap(gravity);
        l.setMargins(px(22), px(22), px(22), 0);
        root.addView(t, l);
        return t;
    }

    /** Puts what is chosen on the screen. */
    private void show() {
        boolean sq = square && !video;
        for (View v : new View[] {view, review, black}) {
            v.getLayoutParams().height = px(sq ? 720 : 540);
            v.requestLayout();
        }
        if (sq)
            bar.setBackground(new GradientDrawable(GradientDrawable.Orientation.BOTTOM_TOP, new int[] {0xB0000000, 0}));
        else
            bar.setBackgroundColor(Color.BLACK);
        shutter.state(video, recording);
        boolean asking = pending != null;
        shutter.setVisibility(asking ? View.INVISIBLE : View.VISIBLE);
        review.setVisibility(asking ? View.VISIBLE : View.GONE);
        gallery.kind(asking || forPhoto || forVideo ? Icon.NO : Icon.GALLERY);
        gallery.setContentDescription(asking ? "다시 찍기" : forPhoto || forVideo ? "취소" : "갤러리");
        flip.kind(asking ? Icon.YES : Icon.SWITCH);
        flip.setContentDescription(asking ? "이 사진 쓰기" : "전면/후면 전환");
        int side = recording ? View.INVISIBLE : View.VISIBLE;
        gallery.setVisibility(side);
        flip.setVisibility(side);
        modes.setVisibility(recording || forPhoto || forVideo ? View.GONE : View.VISIBLE);
        photoTab.setBackground(video ? null : pill(0xFFFFFFFF));
        photoTab.setTextColor(video ? Color.WHITE : Color.BLACK);
        videoTab.setBackground(video ? pill(0xFFFFFFFF) : null);
        videoTab.setTextColor(video ? Color.BLACK : Color.WHITE);
        ratioChip.setText(square ? "1:1" : "4:3");
        ratioChip.setVisibility(video || asking ? View.GONE : View.VISIBLE);
        timerChip.setText(timer == 0 ? "타이머 끔" : TIMERS[timer] + "초");
        timerChip.setTextColor(timer == 0 ? Color.WHITE : BLUE);
        timerChip.setVisibility(video || asking ? View.GONE : View.VISIBLE);
        clock.setVisibility(recording ? View.VISIBLE : View.GONE);
    }

    private void say(String s) {
        message.setText(s);
        message.setVisibility(View.VISIBLE);
    }

    private void turn() {
        float to = (360 - rotation) % 360;
        for (View v : new View[] {gallery, flip}) {
            float d = ((to - v.getRotation()) % 360 + 540) % 360 - 180;
            v.animate().rotationBy(d).setDuration(200).start();
        }
    }

    @Override
    public void onWindowFocusChanged(boolean has) {
        super.onWindowFocusChanged(has);
        WindowInsetsController c = getWindow().getInsetsController();
        if (has && c != null) {
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            c.hide(WindowInsets.Type.systemBars());
        }
    }

    // ----------------------------------------------------------------------------- buttons

    private boolean idle() {
        return !recording && !busy && counting == 0 && pending == null;
    }

    private void left() {
        if (pending != null) {                      // take it again
            pending = null;
            review.setImageDrawable(null);
            show();
        } else if (forPhoto || forVideo) {
            finish();
        } else if (counting == 0) {
            KeyguardManager k = getSystemService(KeyguardManager.class);
            if (k != null && k.isKeyguardLocked())
                k.requestDismissKeyguard(this, new KeyguardManager.KeyguardDismissCallback() {
                    @Override
                    public void onDismissSucceeded() {
                        openGallery();
                    }
                });
            else
                openGallery();
        }
    }

    private void openGallery() {
        Intent i = last == null ? Intent.makeMainSelectorActivity(Intent.ACTION_MAIN, Intent.CATEGORY_APP_GALLERY)
                                : new Intent(Intent.ACTION_VIEW).setDataAndType(last, lastIsVideo ? "video/mp4" : "image/jpeg")
                                      .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        try {
            startActivity(i);
        } catch (RuntimeException e) {
            Log.w(TAG, "gallery", e);
            say("갤러리를 열 수 없어요");
        }
    }

    private void right() {
        if (pending != null) {
            deliver();
        } else if (idle()) {
            flip.animate().rotationBy(180).setDuration(250).withEndAction(this::turn).start();
            front = !front;
            zoom = 1;
            restart();
        }
    }

    private void press() {
        if (counting > 0) {                         // a second press stops the countdown
            counting = 0;
            count.setText("");
            ui.removeCallbacks(tick);
        } else if (recording) {
            stopVideo();
        } else if (!idle() || session == null) {
            return;
        } else if (video) {
            startVideo();
        } else if (TIMERS[timer] > 0) {
            counting = TIMERS[timer] + 1;
            tick.run();
        } else {
            shoot();
        }
    }

    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            counting--;
            count.setText(counting > 0 ? String.valueOf(counting) : "");
            if (counting > 0)
                ui.postDelayed(this, 1000);
            else
                shoot();
        }
    };

    @Override
    public boolean onKeyDown(int code, KeyEvent e) {
        switch (code) {
        case KeyEvent.KEYCODE_VOLUME_UP:
        case KeyEvent.KEYCODE_VOLUME_DOWN:
        case KeyEvent.KEYCODE_CAMERA:
        case KeyEvent.KEYCODE_SPACE:
        case KeyEvent.KEYCODE_HEADSETHOOK:
            if (e.getRepeatCount() == 0)
                press();
            return true;
        default:
            return super.onKeyDown(code, e);
        }
    }

    @Override
    public boolean onKeyUp(int code, KeyEvent e) {
        return code == KeyEvent.KEYCODE_VOLUME_UP || code == KeyEvent.KEYCODE_VOLUME_DOWN || super.onKeyUp(code, e);
    }

    @Override
    public void onBackPressed() {
        if (recording)
            stopVideo();
        else if (pending != null)
            left();
        else
            super.onBackPressed();
    }

    // ----------------------------------------------------------------------------- opening and closing

    @Override
    protected void onResume() {
        super.onResume();
        resumed = true;
        thread = new HandlerThread("camera");
        thread.start();
        bg = new Handler(thread.getLooper());
        if (tilt.canDetectOrientation())
            tilt.enable();
        List<String> need = new ArrayList<>();
        for (String p : new String[] {Manifest.permission.CAMERA, Manifest.permission.RECORD_AUDIO,
                                      Manifest.permission.READ_EXTERNAL_STORAGE})
            if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED)
                need.add(p);
        if (!need.isEmpty() && !asked) {
            asked = true;
            requestPermissions(need.toArray(new String[0]), 1);
            return;
        }
        findLast();
        open();
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] names, int[] results) {
        super.onRequestPermissionsResult(code, names, results);
        if (resumed && device == null)
            open();
    }

    @Override
    protected void onPause() {
        resumed = false;
        counting = 0;
        count.setText("");
        ui.removeCallbacks(tick);
        if (recording)
            stopVideo();
        tilt.disable();
        close();
        thread.quitSafely();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        sound.release();
        super.onDestroy();
    }

    private final Runnable opener = this::open;

    private void restart() {
        show();
        close();
        // After the view has its new shape
        view.removeCallbacks(opener);
        view.post(opener);
    }

    private void close() {
        opening++;
        busy = false;
        session = null;
        if (device != null)
            device.close();
        device = null;
        if (reader != null)
            reader.close();
        reader = null;
        if (viewSurface != null)
            viewSurface.release();
        viewSurface = null;
    }

    private void open() {
        if (!resumed || device != null || !view.isAvailable())
            return;
        if (checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            say("카메라 권한을 허용해 주세요");
            return;
        }
        int turn = ++opening;
        try {
            String id = null;
            for (String s : manager.getCameraIdList()) {
                Integer f = manager.getCameraCharacteristics(s).get(CameraCharacteristics.LENS_FACING);
                if (id == null || (f != null && f == (front ? CameraCharacteristics.LENS_FACING_FRONT
                                                            : CameraCharacteristics.LENS_FACING_BACK)))
                    id = s;
            }
            if (id == null) {
                say("카메라를 찾을 수 없어요");
                return;
            }
            CameraCharacteristics c = manager.getCameraCharacteristics(id);
            Integer o = c.get(CameraCharacteristics.SENSOR_ORIENTATION);
            Float z = c.get(CameraCharacteristics.SCALER_AVAILABLE_MAX_DIGITAL_ZOOM);
            sensor = o == null ? 0 : o;
            maxZoom = z == null ? 1 : Math.min(z, 4);
            active = c.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE);
            StreamConfigurationMap map = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
            Size jpeg = largest(map == null ? null : map.getOutputSizes(ImageFormat.JPEG), square ? 1f : 4f / 3);
            reader = ImageReader.newInstance(jpeg.getWidth(), jpeg.getHeight(), ImageFormat.JPEG, 2);
            reader.setOnImageAvailableListener(this::picture, bg);
            manager.openCamera(id, new CameraDevice.StateCallback() {
                @Override
                public void onOpened(CameraDevice d) {
                    if (turn != opening) {
                        d.close();
                        return;
                    }
                    device = d;
                    message.setVisibility(View.GONE);
                    startPreview(null);
                }

                @Override
                public void onDisconnected(CameraDevice d) {
                    d.close();
                    if (turn == opening)
                        broken("카메라 연결이 끊겼어요\n눌러서 다시 열기");
                }

                @Override
                public void onError(CameraDevice d, int e) {
                    Log.e(TAG, "camera error " + e);
                    d.close();
                    if (turn == opening)
                        broken("카메라를 열 수 없어요\n눌러서 다시 열기");
                }
            }, ui);
        } catch (CameraAccessException | RuntimeException e) {
            Log.e(TAG, "open", e);
            broken("카메라를 열 수 없어요\n눌러서 다시 열기");
        }
    }

    private void broken(String s) {
        if (recording)
            stopVideo();
        close();
        say(s);
    }

    static Size largest(Size[] sizes, float ratio) {
        Size best = null;
        if (sizes != null)
            for (Size s : sizes)
                if (Math.abs((float) s.getWidth() / s.getHeight() - ratio) < 0.02f &&
                    (best == null || (long) s.getWidth() * s.getHeight() > (long) best.getWidth() * best.getHeight()))
                    best = s;
        return best != null ? best : new Size(640, 480);
    }

    /** The preview, and with a recorder the video beside it. */
    private void startPreview(Surface record) {
        SurfaceTexture t = view.getSurfaceTexture();
        if (t == null || device == null)
            return;
        boolean sq = square && !video;
        t.setDefaultBufferSize(720, sq ? 720 : 540);
        if (viewSurface != null)
            viewSurface.release();
        viewSurface = new Surface(t);
        int turn = opening;
        List<OutputConfiguration> out = new ArrayList<>();
        out.add(new OutputConfiguration(viewSurface));
        out.add(new OutputConfiguration(record != null ? record : reader.getSurface()));
        session = null;
        try {
            preview = device.createCaptureRequest(record != null ? CameraDevice.TEMPLATE_RECORD : CameraDevice.TEMPLATE_PREVIEW);
            preview.addTarget(viewSurface);
            if (record != null) {
                preview.addTarget(record);
                preview.set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, new Range<>(30, 30));
            }
            device.createCaptureSession(new SessionConfiguration(SessionConfiguration.SESSION_REGULAR, out,
                    getMainExecutor(), new CameraCaptureSession.StateCallback() {
                @Override
                public void onConfigured(CameraCaptureSession s) {
                    if (turn != opening || device == null)
                        return;
                    session = s;
                    zoomed();
                    if (record != null)
                        beginVideo();
                }

                @Override
                public void onConfigureFailed(CameraCaptureSession s) {
                    if (turn == opening)
                        broken("카메라를 시작할 수 없어요\n눌러서 다시 열기");
                }
            }));
        } catch (CameraAccessException | RuntimeException e) {
            Log.e(TAG, "preview", e);
            broken("카메라를 시작할 수 없어요\n눌러서 다시 열기");
        }
    }

    private Rect crop() {
        int w = Math.round(active.width() / zoom), h = Math.round(active.height() / zoom);
        int x = (active.width() - w) / 2, y = (active.height() - h) / 2;
        return new Rect(x, y, x + w, y + h);
    }

    private void zoomed() {
        if (session == null || preview == null)
            return;
        try {
            if (maxZoom > 1 && active != null)
                preview.set(CaptureRequest.SCALER_CROP_REGION, crop());
            session.setRepeatingRequest(preview.build(), null, bg);
        } catch (CameraAccessException | RuntimeException e) {
            Log.w(TAG, "repeat", e);
        }
        ui.removeCallbacks(hideZoom);
        zoomText.setVisibility(zoom > 1.02f && !recording ? View.VISIBLE : View.GONE);
        zoomText.setText(String.format(Locale.US, "%.1f×", zoom));
        ui.postDelayed(hideZoom, 1500);
    }

    private final Runnable hideZoom = () -> zoomText.setVisibility(View.GONE);

    @Override
    public void onSurfaceTextureAvailable(SurfaceTexture s, int w, int h) {
        open();
    }

    @Override
    public void onSurfaceTextureSizeChanged(SurfaceTexture s, int w, int h) {
    }

    @Override
    public boolean onSurfaceTextureDestroyed(SurfaceTexture s) {
        close();
        return true;
    }

    @Override
    public void onSurfaceTextureUpdated(SurfaceTexture s) {
    }

    // ----------------------------------------------------------------------------- photos

    private int upright() {
        return ((front ? sensor - rotation : sensor + rotation) + 360) % 360;
    }

    private void shoot() {
        if (session == null || device == null || busy)
            return;
        busy = true;
        shutter.setEnabled(false);
        int turn = opening;
        shotRotation = upright();
        try {
            CaptureRequest.Builder b = device.createCaptureRequest(CameraDevice.TEMPLATE_STILL_CAPTURE);
            b.addTarget(reader.getSurface());
            b.set(CaptureRequest.JPEG_ORIENTATION, shotRotation);
            b.set(CaptureRequest.JPEG_QUALITY, (byte) 95);
            if (maxZoom > 1 && active != null)
                b.set(CaptureRequest.SCALER_CROP_REGION, crop());
            session.capture(b.build(), new CameraCaptureSession.CaptureCallback() {
                @Override
                public void onCaptureFailed(CameraCaptureSession s, CaptureRequest r, CaptureFailure f) {
                    if (turn == opening) {
                        ready();
                        say("사진을 찍지 못했어요");
                    }
                }
            }, ui);
            sound.play(MediaActionSound.SHUTTER_CLICK);
            black.setAlpha(1);
            black.animate().alpha(0).setDuration(220).start();
        } catch (CameraAccessException | RuntimeException e) {
            Log.e(TAG, "shoot", e);
            ready();
            broken("사진을 찍지 못했어요\n눌러서 다시 열기");
            return;
        }
        ui.postDelayed(() -> {                      // never leave the button dead
            if (busy && turn == opening) {
                ready();
                broken("사진이 오지 않아요\n눌러서 다시 열기");
            }
        }, 12000);
    }

    private void ready() {
        busy = false;
        shutter.setEnabled(true);
    }

    private void picture(ImageReader r) {
        byte[] data;
        try (Image i = r.acquireNextImage()) {
            if (i == null)
                return;
            ByteBuffer b = i.getPlanes()[0].getBuffer();
            data = new byte[b.remaining()];
            b.get(data);
        } catch (RuntimeException e) {
            Log.w(TAG, "image", e);
            return;
        }
        if (forPhoto) {
            Bitmap b = small(data, 720);
            ui.post(() -> {
                ready();
                pending = data;
                review.setImageBitmap(b);
                show();
            });
            return;
        }
        Uri u = null;
        ContentResolver cr = getContentResolver();
        try {
            u = cr.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, entry("IMG_", ".jpg", "image/jpeg"));
            try (OutputStream o = cr.openOutputStream(u)) {
                o.write(data);
            }
            finished(u);
        } catch (IOException | RuntimeException e) {
            Log.e(TAG, "save", e);
            if (u != null)
                cr.delete(u, null, null);
            ui.post(() -> {
                ready();
                say("사진을 저장하지 못했어요\n저장공간을 확인해 주세요");
            });
            return;
        }
        Uri done = u;
        Bitmap b = small(data, 180);
        ui.post(() -> {
            ready();
            taken(done, false, b);
        });
    }

    private Bitmap small(byte[] jpeg, int want) {
        BitmapFactory.Options o = new BitmapFactory.Options();
        o.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(jpeg, 0, jpeg.length, o);
        o.inJustDecodeBounds = false;
        o.inSampleSize = Math.max(1, Integer.highestOneBit(Math.max(1, Math.min(o.outWidth, o.outHeight) / want)));
        Bitmap b = BitmapFactory.decodeByteArray(jpeg, 0, jpeg.length, o);
        if (b == null || shotRotation == 0 || (o.outWidth > 0 && turnedAlready(jpeg)))
            return b;
        Matrix m = new Matrix();
        m.setRotate(shotRotation);
        return Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true);
    }

    /** True when the driver turned the pixels itself and left no orientation in the file. */
    private static boolean turnedAlready(byte[] jpeg) {
        try {
            int o = new android.media.ExifInterface(new java.io.ByteArrayInputStream(jpeg))
                        .getAttributeInt(android.media.ExifInterface.TAG_ORIENTATION, 0);
            return o == 0 || o == android.media.ExifInterface.ORIENTATION_NORMAL;
        } catch (IOException e) {
            return true;
        }
    }

    private static ContentValues entry(String prefix, String suffix, String type) {
        ContentValues v = new ContentValues();
        v.put(MediaStore.MediaColumns.DISPLAY_NAME,
              prefix + new SimpleDateFormat("yyyyMMdd_HHmmss_SSS", Locale.US).format(new Date()) + suffix);
        v.put(MediaStore.MediaColumns.MIME_TYPE, type);
        v.put(MediaStore.MediaColumns.DATE_TAKEN, System.currentTimeMillis());
        v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DCIM + "/Camera");
        v.put(MediaStore.MediaColumns.IS_PENDING, 1);
        return v;
    }

    private void finished(Uri u) {
        ContentValues v = new ContentValues();
        v.put(MediaStore.MediaColumns.IS_PENDING, 0);
        getContentResolver().update(u, v, null, null);
    }

    private void taken(Uri u, boolean isVideo, Bitmap b) {
        last = u;
        lastIsVideo = isVideo;
        gallery.thumb(b);
        gallery.setScaleX(0.6f);
        gallery.setScaleY(0.6f);
        gallery.animate().scaleX(1).scaleY(1).setDuration(220).start();
    }

    /** The newest photo or video, for the gallery button. Nothing is shown over the lock screen. */
    private void findLast() {
        KeyguardManager k = getSystemService(KeyguardManager.class);
        if (forPhoto || forVideo || (k != null && k.isKeyguardLocked()))
            return;
        Handler h = bg;
        h.post(() -> {
            Uri found = null;
            boolean isVideo = false;
            long newest = -1;
            for (Uri base : new Uri[] {MediaStore.Images.Media.EXTERNAL_CONTENT_URI, MediaStore.Video.Media.EXTERNAL_CONTENT_URI}) {
                Bundle q = new Bundle();
                q.putString(ContentResolver.QUERY_ARG_SQL_SELECTION, MediaStore.MediaColumns.RELATIVE_PATH + "=?");
                q.putStringArray(ContentResolver.QUERY_ARG_SQL_SELECTION_ARGS, new String[] {"DCIM/Camera/"});
                q.putStringArray(ContentResolver.QUERY_ARG_SORT_COLUMNS, new String[] {MediaStore.MediaColumns.DATE_ADDED});
                q.putInt(ContentResolver.QUERY_ARG_SORT_DIRECTION, ContentResolver.QUERY_SORT_DIRECTION_DESCENDING);
                q.putInt(ContentResolver.QUERY_ARG_LIMIT, 1);
                try (Cursor c = getContentResolver().query(base, new String[] {"_id", MediaStore.MediaColumns.DATE_ADDED}, q, null)) {
                    if (c != null && c.moveToFirst() && c.getLong(1) > newest) {
                        newest = c.getLong(1);
                        found = ContentUris.withAppendedId(base, c.getLong(0));
                        isVideo = base == MediaStore.Video.Media.EXTERNAL_CONTENT_URI;
                    }
                } catch (RuntimeException e) {
                    Log.w(TAG, "last", e);
                }
            }
            Bitmap b = null;
            if (found != null)
                try {
                    b = getContentResolver().loadThumbnail(found, new Size(180, 180), null);
                } catch (IOException | RuntimeException e) {
                    Log.w(TAG, "thumbnail", e);
                }
            Uri u = b == null ? null : found;
            boolean v = isVideo;
            Bitmap t = b;
            ui.post(() -> {
                last = u;
                lastIsVideo = v;
                gallery.thumb(t);
            });
        });
    }

    /** Gives the photo to the app that asked for it. */
    private void deliver() {
        byte[] data = pending;
        Intent result = new Intent();
        if (target != null) {
            try (OutputStream o = getContentResolver().openOutputStream(target, "wt")) {
                o.write(data);
            } catch (IOException | RuntimeException e) {
                Log.e(TAG, "deliver", e);
                say("사진을 넘기지 못했어요");
                return;
            }
        } else {
            Bitmap b = small(data, 320);
            float s = 320f / Math.max(b.getWidth(), b.getHeight());
            result = new Intent("inline-data").putExtra("data", s >= 1 ? b
                : Bitmap.createScaledBitmap(b, Math.round(b.getWidth() * s), Math.round(b.getHeight() * s), true));
        }
        setResult(RESULT_OK, result);
        finish();
    }

    // ----------------------------------------------------------------------------- video

    private void startVideo() {
        busy = true;
        shutter.setEnabled(false);
        ContentResolver cr = getContentResolver();
        try {
            videoUri = target != null ? target
                : cr.insert(MediaStore.Video.Media.EXTERNAL_CONTENT_URI, entry("VID_", ".mp4", "video/mp4"));
            file = cr.openFileDescriptor(videoUri, "rw");
            boolean mic = checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED;
            recorder = new MediaRecorder(this);
            if (mic)
                recorder.setAudioSource(MediaRecorder.AudioSource.CAMCORDER);
            recorder.setVideoSource(MediaRecorder.VideoSource.SURFACE);
            recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
            recorder.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
            recorder.setVideoSize(640, 480);
            recorder.setVideoFrameRate(30);
            recorder.setVideoEncodingBitRate(3000000);
            if (mic) {
                recorder.setAudioEncoder(MediaRecorder.AudioEncoder.AAC);
                recorder.setAudioChannels(1);
                recorder.setAudioSamplingRate(48000);
                recorder.setAudioEncodingBitRate(96000);
            }
            recorder.setOrientationHint(upright());
            int limit = getIntent().getIntExtra(MediaStore.EXTRA_DURATION_LIMIT, 0);
            if (forVideo && limit > 0)
                recorder.setMaxDuration(limit * 1000);
            recorder.setOnInfoListener((r, what, x) -> {
                if (what == MediaRecorder.MEDIA_RECORDER_INFO_MAX_DURATION_REACHED)
                    stopVideo();
            });
            recorder.setOnErrorListener((r, what, x) -> {
                Log.e(TAG, "recorder " + what + " " + x);
                stopVideo();
            });
            recorder.setOutputFile(file.getFileDescriptor());
            recorder.prepare();
            startPreview(recorder.getSurface());
        } catch (IOException | RuntimeException e) {
            Log.e(TAG, "video", e);
            dropVideo();
            ready();
            broken("녹화를 시작하지 못했어요\n눌러서 다시 열기");
        }
    }

    private void beginVideo() {
        try {
            recorder.start();
        } catch (RuntimeException e) {
            Log.e(TAG, "start", e);
            dropVideo();
            ready();
            broken("녹화를 시작하지 못했어요\n눌러서 다시 열기");
            return;
        }
        ready();
        recording = true;
        started = SystemClock.elapsedRealtime();
        show();
        running.run();
    }

    private final Runnable running = new Runnable() {
        @Override
        public void run() {
            if (!recording)
                return;
            long s = (SystemClock.elapsedRealtime() - started) / 1000;
            clock.setText(String.format(Locale.US, "● %02d:%02d", s / 60, s % 60));
            ui.postDelayed(this, 500);
        }
    };

    private void dropVideo() {
        if (recorder != null)
            recorder.release();
        recorder = null;
        closeFile();
        if (videoUri != null && target == null)
            getContentResolver().delete(videoUri, null, null);
        videoUri = null;
    }

    private void closeFile() {
        try {
            if (file != null)
                file.close();
        } catch (IOException e) {
            Log.w(TAG, "close", e);
        }
        file = null;
    }

    private void stopVideo() {
        if (!recording)
            return;
        recording = false;
        boolean good = true;
        try {
            recorder.stop();
        } catch (RuntimeException e) {              // too short: nothing was recorded
            Log.w(TAG, "stop", e);
            good = false;
        }
        Uri u = videoUri;
        if (!good) {
            dropVideo();
            say("녹화가 너무 짧아요");
        } else {
            recorder.release();
            recorder = null;
            closeFile();
            videoUri = null;
            if (target == null)
                finished(u);
            if (forVideo) {
                setResult(RESULT_OK, new Intent().setData(u).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));
                finish();
                return;
            }
            if (resumed)
                bg.post(() -> {
                    Bitmap b = null;
                    try {
                        b = getContentResolver().loadThumbnail(u, new Size(180, 180), null);
                    } catch (IOException | RuntimeException e) {
                        Log.w(TAG, "thumbnail", e);
                    }
                    Bitmap t = b;
                    ui.post(() -> taken(u, true, t));
                });
        }
        show();
        if (resumed && device != null)
            startPreview(null);
    }
}
