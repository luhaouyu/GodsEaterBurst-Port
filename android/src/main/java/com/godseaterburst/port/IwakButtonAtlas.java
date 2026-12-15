package com.godseaterburst.port;

import android.content.Context;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.LightingColorFilter;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;

import java.io.InputStream;

/**
 * Lazy-loaded sprite atlas & zero-allocation renderer for the "Iwak" gothic metallic button style.
 * Assets are bundled under android/src/main/assets/iwak/.
 */
public final class IwakButtonAtlas {
    private static final String ASSET_DIR = "iwak/";

    private Bitmap btnL;
    private Bitmap btnZl;
    private Bitmap btnZr;
    private Bitmap btnR;
    private Bitmap btnA;
    private Bitmap btnB;
    private Bitmap btnX;
    private Bitmap btnY;
    private Bitmap dpad;
    private Bitmap stickBase;
    private Bitmap stickKnob;
    private Bitmap btnMinus;
    private Bitmap btnMenu;
    private Bitmap btnPlus;

    private Bitmap iconRebound;
    private Bitmap iconShoot;
    private Bitmap iconTrick;
    private Bitmap iconPass;

    private boolean loaded = false;
    private boolean iconsLoaded = false;

    private final Paint bmpPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Paint glowPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF dst = new RectF();
    private final ColorFilter pressedFilter = new LightingColorFilter(0xFFFFFFFF, 0x00481216);

    public IwakButtonAtlas() {
        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeCap(Paint.Cap.ROUND);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
    }

    public void ensureLoaded(Context ctx) {
        if (loaded || ctx == null) return;
        loaded = true;
        AssetManager am = ctx.getAssets();
        btnL = loadBmp(am, "btn_l.png");
        btnZl = loadBmp(am, "btn_zl.png");
        btnZr = loadBmp(am, "btn_zr.png");
        btnR = loadBmp(am, "btn_r.png");
        btnA = loadBmp(am, "btn_a.png");
        btnB = loadBmp(am, "btn_b.png");
        btnX = loadBmp(am, "btn_x.png");
        btnY = loadBmp(am, "btn_y.png");
        dpad = loadBmp(am, "dpad.png");
        stickBase = loadBmp(am, "stick_base.png");
        stickKnob = loadBmp(am, "stick_knob.png");
        btnMinus = loadBmp(am, "btn_minus.png");
        btnMenu = loadBmp(am, "btn_menu.png");
        btnPlus = loadBmp(am, "btn_plus.png");
        ensureIconsLoaded(ctx);
    }

    public void ensureIconsLoaded(Context ctx) {
        if (iconsLoaded || ctx == null) return;
        iconsLoaded = true;
        AssetManager am = ctx.getAssets();
        iconRebound = loadAssetBmp(am, "icons/icon_rebound.png");
        iconShoot = loadAssetBmp(am, "icons/icon_shoot.png");
        iconTrick = loadAssetBmp(am, "icons/icon_trick.png");
        iconPass = loadAssetBmp(am, "icons/icon_pass.png");
    }

    public Bitmap iconForType(int iconType) {
        if (iconType == LiquidGlassTheme.ICON_REBOUND) return iconRebound;
        if (iconType == LiquidGlassTheme.ICON_SHOOT) return iconShoot;
        if (iconType == LiquidGlassTheme.ICON_TRICK) return iconTrick;
        if (iconType == LiquidGlassTheme.ICON_PASS) return iconPass;
        return null;
    }

    private static Bitmap loadBmp(AssetManager am, String name) {
        return loadAssetBmp(am, ASSET_DIR + name);
    }

    private static Bitmap loadAssetBmp(AssetManager am, String path) {
        try (InputStream in = am.open(path)) {
            BitmapFactory.Options opts = new BitmapFactory.Options();
            opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
            return BitmapFactory.decodeStream(in, null, opts);
        } catch (Exception ignored) {
            return null;
        }
    }

    private void drawSpriteCentered(Canvas c, Bitmap bmp, float cx, float cy, float maxW, float maxH,
                                    boolean pressed, float opacity) {
        if (bmp == null || bmp.isRecycled()) return;
        float bw = bmp.getWidth();
        float bh = bmp.getHeight();
        if (bw <= 0 || bh <= 0) return;
        float scale = Math.min(maxW / bw, maxH / bh) * (pressed ? 0.94f : 1.0f);
        float hw = bw * scale * 0.5f;
        float hh = bh * scale * 0.5f;
        dst.set(cx - hw, cy - hh, cx + hw, cy + hh);
        bmpPaint.setAlpha(Math.max(40, Math.min(255, Math.round(255f * opacity))));
        bmpPaint.setColorFilter(pressed ? pressedFilter : null);
        c.drawBitmap(bmp, null, dst, bmpPaint);
        bmpPaint.setColorFilter(null);
    }

    public void drawStick(Canvas c, float cx, float cy, float wellR,
                          float tiltX, float tiltY,
                          boolean active, boolean selectedForEdit, float opacity) {
        float baseSize = wellR * 2.18f;
        drawSpriteCentered(c, stickBase, cx, cy, baseSize, baseSize, false, opacity);

        float knobSize = wellR * 0.96f;
        float capX = cx + tiltX * wellR * 0.46f;
        float capY = cy + tiltY * wellR * 0.46f;
        drawSpriteCentered(c, stickKnob, capX, capY, knobSize, knobSize, active, opacity);

        if (selectedForEdit) {
            strokePaint.setStrokeWidth(Math.max(2f, wellR * 0.045f));
            strokePaint.setColor(0xFFEF4444);
            c.drawCircle(cx, cy, wellR * 1.06f, strokePaint);
        }
    }

    public void drawDpad(Canvas c, float cx, float cy, float r, int dirMask,
                         boolean selectedForEdit, float opacity) {
        float size = r * 2.18f;
        drawSpriteCentered(c, dpad, cx, cy, size, size, false, opacity);

        // Subtle crimson glow on pressed directional leaf
        if (dirMask != 0) {
            glowPaint.setColor(LiquidGlassTheme.withAlpha(0xEF4444, Math.round(0x66 * opacity)));
            float off = r * 0.54f;
            float hr = r * 0.34f;
            if ((dirMask & 1) != 0) c.drawCircle(cx, cy - off, hr, glowPaint);
            if ((dirMask & 2) != 0) c.drawCircle(cx, cy + off, hr, glowPaint);
            if ((dirMask & 4) != 0) c.drawCircle(cx - off, cy, hr, glowPaint);
            if ((dirMask & 8) != 0) c.drawCircle(cx + off, cy, hr, glowPaint);
        }

        if (selectedForEdit) {
            strokePaint.setStrokeWidth(Math.max(2f, r * 0.045f));
            strokePaint.setColor(0xFFEF4444);
            c.drawCircle(cx, cy, r * 1.08f, strokePaint);
        }
    }

    public void drawBottomBar(Canvas c, RectF bounds,
                              boolean backPressed, boolean menuPressed, boolean startPressed,
                              boolean selectedForEdit, float opacity) {
        float h = bounds.height();
        float r = h * 0.56f;
        float cy = bounds.centerY();
        float cxMenu = bounds.centerX();
        float gap = r * 2.55f;
        float cxBack = cxMenu - gap;
        float cxStart = cxMenu + gap;

        drawSpriteCentered(c, btnMinus, cxBack, cy, r * 2.15f, r * 2.15f, backPressed, opacity);
        drawSpriteCentered(c, btnMenu, cxMenu, cy, r * 1.90f, r * 2.35f, menuPressed, opacity);
        drawSpriteCentered(c, btnPlus, cxStart, cy, r * 2.15f, r * 2.15f, startPressed, opacity);

        if (selectedForEdit) {
            strokePaint.setStrokeWidth(Math.max(2f, h * 0.055f));
            strokePaint.setColor(0xFFEF4444);
            c.drawRoundRect(bounds, h * 0.5f, h * 0.5f, strokePaint);
        }
    }

    public void drawShoulder(Canvas c, RectF bounds, String id, String badge, String label,
                             boolean pressed, boolean selectedForEdit, float opacity) {
        Bitmap bmp = null;
        if ("LT".equals(id)) bmp = btnL;
        else if ("LB".equals(id)) bmp = btnZl;
        else if ("RB".equals(id)) bmp = btnZr;
        else if ("RT".equals(id)) bmp = btnR;

        if (bmp != null) {
            float w = bounds.width() * 1.24f;
            float h = bounds.height() * 1.38f;
            drawSpriteCentered(c, bmp, bounds.centerX(), bounds.centerY(), w, h, pressed, opacity);
            if (selectedForEdit) {
                strokePaint.setStrokeWidth(Math.max(2f, bounds.height() * 0.07f));
                strokePaint.setColor(0xFFEF4444);
                c.drawRoundRect(bounds, bounds.height() * 0.45f, bounds.height() * 0.45f, strokePaint);
            }
            return;
        }

        // Fallback dark gothic metallic pill for optional macros (B+ / TH)
        float corner = bounds.height() * 0.45f;
        glowPaint.setColor(LiquidGlassTheme.withAlpha(pressed ? 0x3B1114 : 0x111216,
                Math.round((pressed ? 0xE6 : 0xCC) * opacity)));
        c.drawRoundRect(bounds, corner, corner, glowPaint);
        strokePaint.setStrokeWidth(Math.max(1.8f, bounds.height() * 0.06f));
        strokePaint.setColor(selectedForEdit ? 0xFFEF4444
                : LiquidGlassTheme.withAlpha(pressed ? 0xEF4444 : 0x9CA3AF, Math.round(0xD8 * opacity)));
        c.drawRoundRect(bounds, corner, corner, strokePaint);
        String txt = (label != null && !label.isEmpty()) ? (badge + " " + label) : badge;
        float ts = bounds.height() * 0.40f;
        textPaint.setTextSize(ts);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setColor(LiquidGlassTheme.withAlpha(0xF3F4F6, Math.round(0xEB * opacity)));
        c.drawText(txt, bounds.centerX(), bounds.centerY() + ts * 0.35f, textPaint);
    }

    public void drawFaceButton(Canvas c, float cx, float cy, float r,
                               String id, int iconType, String subHint, int hintSide,
                               boolean pressed, boolean selectedForEdit, float opacity) {
        Bitmap bmp = null;
        if ("A".equals(id)) bmp = btnA;
        else if ("B".equals(id)) bmp = btnB;
        else if ("X".equals(id)) bmp = btnX;
        else if ("Y".equals(id)) bmp = btnY;

        if (pressed) {
            glowPaint.setColor(LiquidGlassTheme.withAlpha(0xDC2626, Math.round(0x38 * opacity)));
            c.drawCircle(cx, cy, r * 1.12f, glowPaint);
        }

        float size = r * 2.28f;
        drawSpriteCentered(c, bmp, cx, cy, size, size, pressed, opacity);

        // Crisp high-res basketball action artwork centered inside the gothic medallion
        Bitmap iconBmp = iconForType(iconType);
        if (iconBmp != null && !iconBmp.isRecycled()) {
            float isz = r * 1.24f;
            drawSpriteCentered(c, iconBmp, cx, cy, isz, isz, pressed, opacity);
        } else if (iconType != LiquidGlassTheme.ICON_NONE) {
            float scale = pressed ? 0.94f : 1.0f;
            float iconSize = r * 0.44f * scale;
            int shadowCol = LiquidGlassTheme.withAlpha(0x000000, Math.round(0xA0 * opacity));
            LiquidGlassTheme.drawActionIcon(c, cx, cy + r * 0.04f, iconSize, iconType, shadowCol);
            int iconCol = LiquidGlassTheme.withAlpha(pressed ? 0xFFFFFF : 0xE5E7EB,
                    Math.round((pressed ? 0xFF : 0xE8) * opacity));
            LiquidGlassTheme.drawActionIcon(c, cx, cy, iconSize, iconType, iconCol);
        }

        if (selectedForEdit) {
            strokePaint.setStrokeWidth(Math.max(2f, r * 0.065f));
            strokePaint.setColor(0xFFEF4444);
            c.drawCircle(cx, cy, r * 1.06f, strokePaint);
        }

        if (subHint != null && !subHint.isEmpty()) {
            float hs = r * 0.27f;
            textPaint.setTextSize(hs);
            textPaint.setColor(LiquidGlassTheme.withAlpha(0xE5E7EB, Math.round(0xB8 * opacity)));
            if (hintSide < 0) {
                textPaint.setTextAlign(Paint.Align.RIGHT);
                c.drawText(subHint, cx - r * 1.18f, cy + hs * 0.35f, textPaint);
            } else if (hintSide == 1) {
                textPaint.setTextAlign(Paint.Align.LEFT);
                c.drawText(subHint, cx + r * 1.18f, cy + hs * 0.35f, textPaint);
            } else if (hintSide == 2) {
                textPaint.setTextAlign(Paint.Align.CENTER);
                c.drawText(subHint, cx, cy + r * 1.36f, textPaint);
            } else {
                textPaint.setTextAlign(Paint.Align.CENTER);
                c.drawText(subHint, cx, cy - r * 1.16f, textPaint);
            }
            textPaint.setTextAlign(Paint.Align.CENTER);
        }
    }
}
