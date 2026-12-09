// Home: a carousel of big tiles. Installed apps come first, so the first app is
// selected when the Cardputer is turned on; then SmartBoot's own tiles.
#include <algorithm>
#include "apps.h"
#include "sdcard.h"
#include "screens.h"

using ui::Icon;

namespace {

struct Item { const char* name; const char* desc; Icon icon; uint16_t color; };
const Item ITEMS[] = {
    {"Firmware Store", "Find and install new firmware", Icon::Store, rgb(0x4F8CFF)},
    {"SD Card", "Install .bin files from your SD card", Icon::SdCard, rgb(0x2FCB8A)},
    {"Transfer files", "Copy files to your SD card", Icon::Transfer, rgb(0xFF6FAE)},
    {"Wi-Fi", "Get online to download firmware", Icon::Wifi, rgb(0x9B7BFF)},
    {"Settings", "Brightness, sound and colors", Icon::Gear, rgb(0xFF9A3D)},
    {"About", "Device info and key guide", Icon::Info, rgb(0x6E8BB3)},
};
constexpr int FIXED = sizeof(ITEMS) / sizeof(ITEMS[0]);
constexpr int TILE_SIZE = 56;
constexpr int FRAME_PADDING = 4;

class Home : public Screen {
    int sel = 0;
    float pos = 0;  // animated position of the carousel
    String selectSd;

    int appCount() const { return apps::count() + sdcard::installed().size(); }
    int count() const { return appCount() + FIXED; }
    bool isApp(int i) const { return i < appCount(); }
    bool isSdApp(int i) const { return isApp(i) && i >= apps::count(); }
    const sdcard::Installed& sdApp(int i) const { return sdcard::installed()[i - apps::count()]; }
    const Item& fixed(int i) const { return ITEMS[i - appCount()]; }
    const String& appName(int i) const { return isSdApp(i) ? sdApp(i).name : apps::get(i).name; }
    const String& appVersion(int i) const { return isSdApp(i) ? sdApp(i).version : apps::get(i).version; }
    uint16_t colorOf(int i) const {
        if (!isApp(i)) return fixed(i).color;
        return rgb(isSdApp(i) ? sdApp(i).color : apps::get(i).color);
    }

    void launch(const App& app) {
        canvas.fillScreen(col::bg);
        canvas.setFont(font::title());
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(col::text);
        canvas.drawString(String("Starting ") + app.name + "...", 120, 67);
        canvas.pushSprite(&M5Cardputer.Display, 0, 0);
        String err;
        if (!apps::launch(app, &err)) ui::toast(err.c_str(), col::danger);  // restarts on success
    }

    void open(int i) {
        if (isSdApp(i)) {
            Firmware fw;
            const installer::Check check = sdcard::checkInstalled(sdApp(i), fw);
            if (check.plan.ok) nav::push(screens::install(fw, check, true));
            else {
                sdcard::unmount();
                ui::toast(check.plan.reason.c_str(), col::danger);
            }
            return;
        }
        if (isApp(i)) return launch(apps::get(i));
        switch (i - appCount()) {
            case 0: nav::push(screens::store()); break;
            case 1: nav::push(screens::sdBrowser()); break;
            case 2: nav::push(screens::transfer()); break;
            case 3: nav::push(screens::wifi()); break;
            case 4: nav::push(screens::settings()); break;
            case 5: nav::push(screens::about()); break;
        }
    }

    // An installed app's tile: its color with the first letter of its name.
    void appTile(int i, int x, int cy, int size, float t) {
        uint16_t c = mix(colorOf(i), col::surface, t * 170);
        canvas.fillSmoothRoundRect(x - size / 2, cy - size / 2, size, size, size / 4, c);
        char letter[2] = {static_cast<char>(toupper(static_cast<unsigned char>(appName(i)[0]))), 0};
        canvas.setFont(font::big());
        canvas.setTextSize(float(size) / TILE_SIZE);
        canvas.setTextDatum(middle_center);
        canvas.setTextColor(mix(TFT_WHITE, c, t * 120));
        canvas.drawString(letter, x, cy + 1);
        canvas.setTextSize(1);
    }

    void pageDots(int n) const {
        constexpr int size = 4, gap = 2, expansion = 6, margin = 8;
        const int step = size + gap;
        const int shown = min(n, (SCREEN_W - 2 * margin - expansion + gap) / step);
        const float focus = constrain(pos, 0.0f, float(n - 1));
        const int active = int(focus);
        const int first = constrain(active - shown / 2, 0, n - shown);
        const int totalWidth = shown * step - gap + expansion;
        int x = (SCREEN_W - totalWidth) / 2;

        // Share the extra width between adjacent dots so the row stays centered.
        const int nextGrowth = lroundf((focus - active) * expansion);

        for (int slot = 0; slot < shown; ++slot) {
            const int i = first + slot;
            const int growth = i == active ? expansion - nextGrowth : i == active + 1 ? nextGrowth : 0;
            const int width = size + growth;
            const uint16_t idle = isApp(i) ? col::muted : col::faint;
            canvas.fillSmoothRoundRect(x, 113, width, size, size / 2,
                                       mix(idle, accent(), growth * 255 / expansion));
            x += width + gap;
        }
    }

public:
    void selectSdApp(const String& path) { selectSd = path; }

    void onEnter() override {
        sdcard::refreshInstalled();
        if (selectSd.length()) {
            for (int i = apps::count(); i < appCount(); ++i)
                if (sdApp(i).path == selectSd) { sel = i; break; }
            selectSd = "";
        }
        sel = min(sel, count() - 1);
        pos = sel;
    }

    void onKey(const KeyEvent& e) override {
        switch (e.key) {
            case Key::Left: case Key::Up: sel = max(0, sel - 1); break;
            case Key::Right: case Key::Down: sel = min(count() - 1, sel + 1); break;
            case Key::Ok: open(sel); break;
            case Key::Tab:
                if (sel < apps::count()) nav::push(screens::confirmRemove(apps::get(sel)));
                break;
            case Key::Char:
                if (e.ch >= '1' && e.ch <= '9' && e.ch - '1' < count()) open(e.ch - '1');
                break;
            default: break;
        }
    }
    bool update() override {
        sel = min(sel, count() - 1);  // an app may have been removed
        return ui::approach(pos, sel, 0.3f);
    }

    void draw() override {
        canvas.fillScreen(col::bg);
        ui::statusBar(APP_NAME);

        const int n = count(), cy = 49;
        const int frameSize = TILE_SIZE + 2 * FRAME_PADDING;
        const int frameRadius = TILE_SIZE / 4 + FRAME_PADDING;
        const int frameX = SCREEN_W / 2 - frameSize / 2, frameY = cy - frameSize / 2;
        ui::fillFramedRoundRect(frameX, frameY, frameSize, frameSize, frameRadius,
                               col::bg, mix(colorOf(sel), col::bg, 110));

        // Far tiles first so the centre one overlaps its neighbours.
        int order[n];
        for (int i = 0; i < n; i++) order[i] = i;
        std::sort(order, order + n, [&](int a, int b) { return fabsf(a - pos) > fabsf(b - pos); });
        for (int i : order) {
            float d = i - pos;
            if (fabsf(d) > 2.5f) continue;
            float t = min(1.0f, fabsf(d));
            int size = TILE_SIZE - 18 * t;
            int x = 120 + d * 70;
            if (isApp(i)) {
                appTile(i, x, cy, size, t);
            } else {
                uint16_t c = mix(fixed(i).color, col::surface, t * 170);
                canvas.fillSmoothRoundRect(x - size / 2, cy - size / 2, size, size, size / 4, c);
                ui::drawIcon(fixed(i).icon, x, cy, size * 0.58f, mix(TFT_WHITE, c, t * 120), c);
            }
        }
        String name = isApp(sel) ? appName(sel) : String(fixed(sel).name);
        String desc = isApp(sel) ? (isSdApp(sel) ? "SD app" : "Installed app") : fixed(sel).desc;
        if (isApp(sel) && appVersion(sel).length()) desc += " - " + appVersion(sel);
        canvas.setFont(font::title());
        canvas.setTextDatum(top_center);
        canvas.setTextColor(col::text);
        String shown = name;
        while (shown.length() > 3 && canvas.textWidth(shown) > 228) shown.remove(shown.length() - 1);
        if (shown != name) shown += "..";
        canvas.drawString(shown, 120, 84);
        canvas.setFont(font::small());
        canvas.setTextColor(col::muted);
        canvas.drawString(desc, 120, 101);

        pageDots(n);
        if (isSdApp(sel))
            ui::footer({{"lr", "choose"}, {"ok", "start"}});
        else if (isApp(sel))
            ui::footer({{"lr", "choose"}, {"ok", "start"}, {"tab", "remove"}});
        else
            ui::footer({{"lr", "choose"}, {"ok", "open"}, {"1-9", "jump"}});
    }
};

Home homeScreen;

}  // namespace

namespace screens {
Screen* home() { return &homeScreen; }
Screen* homeWithSdApp(const String& path) { homeScreen.selectSdApp(path); return &homeScreen; }
}
