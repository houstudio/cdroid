/* blittest2.cc - compose-level GFXBlit OVER probe (v2, no themed containers).
 *
 * v1 (blittest.cc) put its translucent rows inside a themed AlertDialog whose
 * OPAQUE #303030 windowBackground consumed the translucency INSIDE the window
 * surface before the compositor ever saw it - all three over-modes rendered
 * the same (correct) flat colors and proved nothing about GFXBlit.
 *
 * v2 uses bare windows with NO background, so the alpha travels all the way
 * to composeSurfaces' per-window blit:
 *
 *   W1 bottom  fullscreen opaque 8-bar window (the reference content)
 *   W2 top     whole-window setAlpha(0.5) over an OPAQUE white fill
 *              -> tests the fade route: compose passes GFXBlitOpt{OVER,128}
 *                 (rk3506: src.global_alpha + PRE_MUL|SRC_OVER)
 *   W3 middle  background-less window with per-pixel translucent rows
 *              -> tests per-pixel OVER: the surface really carries a<255 to
 *                 the blit
 *
 * One photo is a full verdict. CORRECT rendering:
 *   W2  : every bar shows through LIGHTENED ~50% (pale bars), text half-faded
 *   W3 A: opaque white fully covers the bars
 *   W3 C: bars show through DARKENED ~50%
 *   W3 D: bars show through LIGHTENED ~50%
 *   W3 E: left = bars with faint red tint, right = bars with strong blue tint
 * A flat uniform gray/black C or D row = per-pixel alpha lost on the way to
 * the blit. W2 rendering flat opaque white = the fade (GFXBlitOpt.alpha) not
 * applied; W2 showing bars at full brightness = fade over-blended.
 *
 * Compare under: (default) / CDROID_RGA_OVER=raw / =sw  (rk3506 backend).
 */
#include <cdroid.h>
#include <cdlog.h>
using namespace cdroid;

/* W1: fullscreen opaque color bars - identical to blittest.cc's BarsWindow. */
class BarsWindow : public Window {
public:
    BarsWindow(int x, int y, int w, int h) : Window(x, y, w, h) {}
    void onDraw(Canvas& canvas) override {
        const float W = getWidth(), H = getHeight();
        canvas.set_source_rgb(0, 0, 0);
        canvas.rectangle(0, 0, W, 100);
        canvas.fill();
        canvas.set_source_rgb(1, 1, 1);
        canvas.set_font_size(26);
        canvas.move_to(10, 38);
        canvas.show_text("GFXBlit compose probe v2");
        canvas.set_font_size(20);
        canvas.move_to(10, 72);
        canvas.show_text("W2/W3 must show bars through");
        static const float bars[8][3] = {
            {1,0,0},{0,1,0},{0,0,1},{0,1,1},{1,0,1},{1,1,0},{1,1,1},{0,0,0}
        };
        const float bh = (H - 100) / 8.0f;
        for (int i = 0; i < 8; i++) {
            canvas.set_source_rgb(bars[i][0], bars[i][1], bars[i][2]);
            canvas.rectangle(0, 100 + i * bh, W, bh + 1);
            canvas.fill();
        }
    }
};

/* W2: whole-window compositional fade. Opaque white content + setAlpha(0.5):
 * the surface pixels are a=255 white; ONLY the blit-level alpha halves it.
 * This is exactly what a popup mid-enter-fade looks like on screen.
 * NB: plain Window(x,y,w,h) ctor (the BarsWindow/v1-proven path) - the
 * themeWindowAnimations=false Context* ctor left its windows un-composed on
 * the board, so the theme dressing runs and we strip what we must AFTER. */
class FadeWindow : public Window {
public:
    FadeWindow(int x, int y, int w, int h) : Window(x, y, w, h) {
        clearEnterTransition();   /* undo the themed pre-snap (alpha 0) */
        setBackground(nullptr);   /* no theme windowBackground - keep it bare */
        setAlpha(0.5f);           /* purely compositional, stays forever */
        postDelayed([this]() { setAlpha(0.5f); }, 1200);  /* re-assert post-anim */
    }
    void onDraw(Canvas& canvas) override {
        const float W = getWidth(), H = getHeight();
        canvas.set_source_rgb(1, 1, 1);          /* OPAQUE white content */
        canvas.rectangle(0, 0, W, H);
        canvas.fill();
        canvas.set_source_rgb(0, 0, 0);
        canvas.set_font_size(24);
        canvas.move_to(12, 44);
        canvas.show_text("W2 fade 0.5: expect pale bars");
        canvas.move_to(12, 78);
        canvas.show_text("flat white = fade lost");
    }
};

/* W3: per-pixel translucent rows on a background-less window. Unlike v1 these
 * rows are the TOP-LEVEL surface content - nothing opaque sits under them
 * inside this surface, so their alpha reaches the compositor verbatim. */
class PixelWindow : public Window {
public:
    PixelWindow(int x, int y, int w, int h) : Window(x, y, w, h) {
        clearEnterTransition();   /* same discipline as FadeWindow */
        setBackground(nullptr);
        /* FadeWindow's exact ctor recipe (the one combination proven to draw
         * on the board); 0.999 composes as salpha=255 - visually opaque, but
         * rides the same window state that got FadeWindow scheduled. */
        setAlpha(0.999f);
        postDelayed([this]() { setAlpha(0.999f); }, 1200);
    }
    void onDraw(Canvas& canvas) override {
        const float w = getWidth(), H = getHeight();
        const float strip = 76.f, rh = (H - strip) / 4.0f;
        canvas.set_source_rgb(0.1, 0.1, 0.1);    /* opaque legend strip */
        canvas.rectangle(0, 0, w, strip);
        canvas.fill();
        canvas.set_source_rgb(1, 1, 1);
        canvas.set_font_size(21);
        canvas.move_to(10, 30);
        canvas.show_text("W3 per-pixel OVER (no bg)");
        canvas.move_to(10, 60);
        canvas.show_text("A cover | C dim | D pale | E tint");
        /* A: opaque white - must fully cover the bars */
        canvas.set_source_rgba(1, 1, 1, 1.0);
        canvas.rectangle(0, strip, w, rh);
        canvas.fill();
        canvas.set_source_rgb(0, 0, 0);
        canvas.set_font_size(24);
        canvas.move_to(12, strip + rh * 0.6);
        canvas.show_text("A opaque");
        /* C: 50% translucent black - bars darkened by half */
        canvas.set_source_rgba(0, 0, 0, 0.5);
        canvas.rectangle(0, strip + rh, w, rh);
        canvas.fill();
        canvas.set_source_rgb(1, 1, 1);
        canvas.move_to(12, strip + rh * 1.6);
        canvas.show_text("C 50%Bk");
        /* D: 50% translucent white - bars lightened by half */
        canvas.set_source_rgba(1, 1, 1, 0.5);
        canvas.rectangle(0, strip + rh * 2, w, rh);
        canvas.fill();
        canvas.set_source_rgb(0, 0, 0);
        canvas.move_to(12, strip + rh * 2.6);
        canvas.show_text("D 50%Wt");
        /* E: 25% red | 75% blue tints */
        canvas.set_source_rgba(1, 0, 0, 0.25);
        canvas.rectangle(0, strip + rh * 3, w / 2, rh);
        canvas.fill();
        canvas.set_source_rgba(0, 0, 1, 0.75);
        canvas.rectangle(w / 2, strip + rh * 3, w / 2, rh);
        canvas.fill();
        canvas.set_source_rgb(1, 1, 1);
        canvas.move_to(12, strip + rh * 3.6);
        canvas.show_text("E 25%R|75%B");
    }
};

int main(int argc, const char* argv[]) {
    App app(argc, argv);
    new BarsWindow(0, 0, -1, -1);              /* W1: bottom, full screen */
    new FadeWindow(0, 130, 480, 260);          /* W2: fade test band      */
    new PixelWindow(0, 420, 480, 760);         /* W3: per-pixel test band */
    return app.exec();
}
