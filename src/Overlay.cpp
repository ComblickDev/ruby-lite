#include "Overlay.hpp"

#include "Config.hpp"
#include "Game.hpp"
#include "Replay.hpp"

#include <Geode/Geode.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/OverlayManager.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/cocos/robtop/mouse_dispatcher/CCMouseDispatcher.h>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <deque>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace geode::prelude;
using namespace Ruby;

namespace {

constexpr char const* kVersion = "v1.1.0";
constexpr float DW = 1280.f;
constexpr float DH = 720.f;
constexpr float PW = 1120.f;
constexpr float PH = 620.f;
constexpr float VIEW_BOTTOM = 58.f;
constexpr float VIEW_TOP = PH - 132.f;
constexpr float CONTENT_X = 240.f;
constexpr float CONTENT_W = 856.f;
constexpr float COL_GAP = 14.f;

struct Palette {
    ccColor3B accent;
    ccColor3B light;
    ccColor3B deep;
};

Palette paletteFor(int idx) {
    switch (idx) {
        case 1: return {{196, 14, 46}, {255, 92, 116}, {92, 8, 24}};
        case 2: return {{240, 64, 116}, {255, 150, 184}, {128, 26, 62}};
        case 3: return {{242, 90, 36}, {255, 164, 100}, {128, 40, 16}};
        case 4: return {{255, 28, 84}, {255, 124, 158}, {118, 8, 42}};
        case 5: return {{174, 18, 22}, {240, 82, 74}, {74, 8, 12}};
        default: return {{232, 38, 64}, {255, 108, 130}, {118, 14, 32}};
    }
}

ccColor4F cf(ccColor4B c) {
    return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
}

ccColor4B withAlpha(ccColor3B c, float a) {
    return {c.r, c.g, c.b, static_cast<GLubyte>(std::clamp(a, 0.f, 255.f))};
}

ccColor3B blend(ccColor3B a, ccColor3B b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return {
        static_cast<GLubyte>(std::lround(a.r + (b.r - a.r) * t)),
        static_cast<GLubyte>(std::lround(a.g + (b.g - a.g) * t)),
        static_cast<GLubyte>(std::lround(a.b + (b.b - a.b) * t)),
    };
}

void drawRR(CCDrawNode* d, float x, float y, float w, float h, float r, ccColor4B fill) {
    if (!d || w <= 0.f || h <= 0.f || fill.a == 0) return;
    r = std::min(r, std::min(w, h) * 0.5f);
    auto f = cf(fill);
    if (r <= 0.5f) {
        d->drawRect({x, y}, {x + w, y + h}, f, 0.f, f);
        return;
    }
    d->drawRect({x + r, y}, {x + w - r, y + h}, f, 0.f, f);
    d->drawRect({x, y + r}, {x + w, y + h - r}, f, 0.f, f);
    d->drawDot({x + r, y + r}, r, f);
    d->drawDot({x + w - r, y + r}, r, f);
    d->drawDot({x + r, y + h - r}, r, f);
    d->drawDot({x + w - r, y + h - r}, r, f);
}

void drawRRBorder(CCDrawNode* d, float x, float y, float w, float h, float r, ccColor4B fill, ccColor4B border, float bw) {
    if (bw <= 0.f) {
        drawRR(d, x, y, w, h, r, fill);
        return;
    }
    drawRR(d, x, y, w, h, r, border);
    drawRR(d, x + bw, y + bw, w - 2.f * bw, h - 2.f * bw, std::max(0.f, r - bw), fill);
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trim(std::string const& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::vector<std::string> splitTokens(std::string const& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        size_t j = i;
        while (j < s.size() && !std::isspace(static_cast<unsigned char>(s[j]))) ++j;
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

std::string shorten(std::string s, size_t maxLen) {
    if (s.size() <= maxLen) return s;
    if (maxLen <= 3) return s.substr(0, maxLen);
    return s.substr(0, maxLen - 3) + "...";
}

float easeOutCubic(float t) {
    t = std::clamp(t, 0.f, 1.f);
    float u = 1.f - t;
    return 1.f - u * u * u;
}

float easeInCubic(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * t;
}

float easeOutBack(float t) {
    t = std::clamp(t, 0.f, 1.f);
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.f;
    float u = t - 1.f;
    return 1.f + c3 * u * u * u + c1 * u * u;
}

float easeInBack(float t) {
    t = std::clamp(t, 0.f, 1.f);
    constexpr float c1 = 1.70158f;
    constexpr float c3 = c1 + 1.f;
    return c3 * t * t * t - c1 * t * t;
}

bool isMobile() {
#if defined(GEODE_IS_ANDROID) || defined(GEODE_IS_ANDROID32) || defined(GEODE_IS_ANDROID64) || defined(GEODE_IS_IOS)
    return true;
#else
    return false;
#endif
}

geode::Label* addText(CCNode* parent, std::string const& text, CCPoint pos, float height, ccColor4B color,
                      float ax = 0.f, float ay = 0.5f, float maxWidth = 0.f) {
    auto* l = geode::Label::create(text, "bigFont.fnt");
    if (!l) return nullptr;
    auto sz = l->getContentSize();
    float s = height / std::max(1.f, sz.height);
    if (maxWidth > 0.f && sz.width * s > maxWidth) {
        s = maxWidth / std::max(1.f, sz.width);
    }
    l->setScale(s);
    l->setColor({color.r, color.g, color.b});
    l->setOpacity(color.a);
    l->setAnchorPoint({ax, ay});
    l->setPosition(pos);
    parent->addChild(l);
    return l;
}

} // namespace

class RubyOverlay : public cocos2d::CCLayer {
public:
    static RubyOverlay* create() {
        auto* ret = new RubyOverlay();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool init() override;
    void onEnter() override;
    void onExit() override;
    void update(float dt) override;
    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    bool scrollWheel(float y, float x) override;

    void toggleMenu();
    bool menuOpen() const { return m_state == State::Opening || m_state == State::Open; }
    void refreshFromConfig();

private:
    enum class State { Closed, Opening, Open, Closing };
    enum class Press { None, Card, Viewport, Category, Close, Chip, Scrollbar, PanelEmpty, Backdrop };

    // Nodes -----------------------------------------------------------------
    CCNode* m_root = nullptr;
    cocos2d::CCNodeRGBA* m_panel = nullptr;
    CCDrawNode* m_panelDraw = nullptr;
    CCDrawNode* m_sweepDraw = nullptr;
    CCNode* m_dynamic = nullptr;
    CCSprite* m_titleGem = nullptr;
    CCSprite* m_iconSprite = nullptr;
    CCLayerColor* m_backdrop = nullptr;
    CCLayerColor* m_flashLayer = nullptr;
    CCLayerColor* m_fadeLayer = nullptr;
    CCDrawNode* m_fxDraw = nullptr;
    CCDrawNode* m_hudDraw = nullptr;
    geode::TextInput* m_searchInput = nullptr;
    CCDrawNode* m_toastDraw = nullptr;
    geode::Label* m_toastLabel = nullptr;
    geode::Label* m_badgeLabel = nullptr;
    geode::Label* m_badgeShadow = nullptr;
    std::unordered_map<std::string, geode::Label*> m_hudLabels;
    std::unordered_map<std::string, geode::Label*> m_hudShadows;

    // Runtime state ---------------------------------------------------------
    CCSize m_winSize{0.f, 0.f};
    State m_state = State::Closed;
    float m_animTime = 0.f;
    float m_animDur = 0.28f;
    float m_time = 0.f;
    CCPoint m_rootPos{0.f, 0.f};
    float m_rootScale = 1.f;

    // Menu state ------------------------------------------------------------
    int m_catIndex = 0;
    std::string m_search;
    std::vector<FeatureDef const*> m_filtered;
    std::vector<int> m_scrollMemory;
    int m_scrollRow = 0;
    bool m_onlyEnabled = false;

    // Press state -----------------------------------------------------------
    Press m_press = Press::None;
    CCPoint m_touchStartLocal{0.f, 0.f};
    int m_startRow = 0;
    int m_pressedIndex = -1;
    int m_pressedCat = -1;
    bool m_dragScroll = false;
    bool m_dragScrollbar = false;

    // Icon state ------------------------------------------------------------
    float m_iconNX = 0.90f;
    float m_iconNY = 0.62f;
    bool m_iconCustom = false;
    int m_lastCorner = 0;
    bool m_iconTouchActive = false;
    bool m_iconDragging = false;
    CCPoint m_iconTouchStart{0.f, 0.f};
    CCPoint m_iconStartPos{0.f, 0.f};
    CCPoint m_iconDragPos{0.f, 0.f};
    CCPoint m_iconVisualPos{0.f, 0.f};
    float m_iconPressAnim = 1.f;
    float m_iconSize = 60.f;
    float m_openFromWorldX = 0.f;
    float m_openFromWorldY = 0.f;

    // Toast / confirm -------------------------------------------------------
    std::string m_toastText;
    float m_toastTimer = 0.f;
    std::string m_confirmKey;
    float m_confirmTimer = 0.f;

    // HUD -------------------------------------------------------------------
    std::deque<float> m_fpsHistory;
    float m_fpsSampleTimer = 0.f;
    float m_fpsSmooth = 60.f;

    // Helpers ---------------------------------------------------------------
    Palette pal() const { return paletteFor(Ruby::choice("ui-theme")); }
    float accentMul() const {
        static constexpr float vals[] = {0.68f, 0.86f, 1.0f};
        return vals[std::clamp(Ruby::choice("ui-accent-intensity"), 0, 2)];
    }
    float panelRadius() const {
        static constexpr float vals[] = {6.f, 18.f, 28.f, 40.f};
        return vals[std::clamp(Ruby::choice("ui-corner"), 0, 3)];
    }
    float tileRadius() const {
        static constexpr float vals[] = {5.f, 12.f, 18.f, 26.f};
        return vals[std::clamp(Ruby::choice("ui-corner"), 0, 3)];
    }
    static float catY(int i) { return PH - 108.f - i * 40.f; }
    int getColumns() const {
        int c = Ruby::choice("ui-columns");
        return c == 1 ? 1 : 2;
    }
    float getCardHeight() const {
        static constexpr float vals[] = {62.f, 54.f, 46.f};
        return vals[std::clamp(Ruby::choice("ui-row-density"), 0, 2)];
    }
    float getRowGap() const {
        static constexpr float vals[] = {10.f, 10.f, 8.f};
        return vals[std::clamp(Ruby::choice("ui-row-density"), 0, 2)];
    }
    float getCardWidth(int cols) const {
        return cols <= 1 ? CONTENT_W : (CONTENT_W - COL_GAP) * 0.5f;
    }
    int getVisibleRows() const {
        float cardH = getCardHeight();
        float pitch = cardH + getRowGap();
        return std::max(1, static_cast<int>((VIEW_TOP - VIEW_BOTTOM + getRowGap()) / pitch));
    }
    int totalRows() const {
        int cols = getColumns();
        return (static_cast<int>(m_filtered.size()) + cols - 1) / cols;
    }
    int maxScrollRow() const { return std::max(0, totalRows() - getVisibleRows()); }
    static bool isActiveFeature(FeatureDef const& f) {
        if (f.type == FType::Toggle) return Ruby::on(f.key);
        if (f.type == FType::Choice) return Ruby::choice(f.key) != f.defaultIndex;
        return false;
    }
    float animDuration() const {
        if (!Ruby::on("ui-smooth-anim")) return 0.001f;
        static constexpr float vals[] = {0.001f, 0.16f, 0.28f, 0.45f};
        return std::max(0.001f, vals[std::clamp(Ruby::choice("ui-anim-speed"), 0, 3)]);
    }
    float iconSizeSetting() const {
        static constexpr float vals[] = {44.f, 52.f, 60.f, 68.f, 76.f};
        float s = vals[std::clamp(Ruby::choice("ui-icon-size"), 0, 4)];
        if (m_winSize.width > 0.f && m_winSize.height > 0.f) {
            // Keep the icon at the same relative size on every screen density.
            float fit = std::min(m_winSize.width / DW, m_winSize.height / DH);
            s *= std::clamp(fit, 0.45f, 3.0f);
            s = std::min(s, std::min(m_winSize.width, m_winSize.height) * 0.20f);
        }
        return std::max(24.f, s);
    }
    bool iconAllowed() const { return isMobile() || Ruby::on("ui-desktop-icon"); }
    CCPoint clampIconPos(CCPoint p) const {
        // The glass texture is drawn at 1.2x the logical icon size.
        float pad = std::max(12.f, m_iconSize * 0.62f);
        float x = std::clamp(p.x, pad, std::max(pad, m_winSize.width - pad));
        float y = std::clamp(p.y, pad, std::max(pad, m_winSize.height - pad));
        return {x, y};
    }
    CCPoint iconBasePos() const {
        float x = std::clamp(m_iconNX, 0.f, 1.f) * m_winSize.width;
        float y = std::clamp(m_iconNY, 0.f, 1.f) * m_winSize.height;
        return clampIconPos({x, y});
    }
    void saveIconPos() {
        Mod::get()->setSavedValue("ui-icon-nx", static_cast<double>(m_iconNX));
        Mod::get()->setSavedValue("ui-icon-ny", static_cast<double>(m_iconNY));
        Mod::get()->setSavedValue("ui-icon-custom", m_iconCustom);
    }
    void applyIconCorner(bool force);
    void selectCategory(int idx);
    void openMenu();
    void closeMenu();
    void showToast(std::string const& text, float seconds = 2.2f);
    void hideToast();
    void updateToast(float dt);
    void activateFeature(FeatureDef const* f);
    void executeAction(FeatureDef const* f);
    void resetTheme();
    void resetLayout();
    void resetAllMenu();
    void clearSearch();
    void refreshSearchInput();

    // Layout / drawing ------------------------------------------------------
    void updateWindow();
    void updateRootTransform();
    void updateAnimations(float dt);
    void updateIcon(float dt);
    void updateFx(float dt);
    void updateSweep(float dt);
    void updateHud(float dt);
    void rebuildAll();
    void drawHudBackground(float x, float y, float w, float h, float radius, float alpha, Palette const& p);

    // Hit testing -----------------------------------------------------------
    bool inChip(CCPoint const& local) const;
    bool inClose(CCPoint const& local) const;
    bool inSearch(CCPoint const& local) const;
    int hitCategory(CCPoint const& local) const;
    int cardIndexAt(CCPoint const& local) const;
    bool inScrollbar(CCPoint const& local) const;
    int scrollbarRow(CCPoint const& local) const;
    void scrollToRow(int row);

    // HUD labels ------------------------------------------------------------
    geode::Label* getHudLabel(std::string const& key, bool shadow);
    geode::Label* getBadgeLabel(bool shadow);
    void hideHudLabels();

    // Touch helpers ---------------------------------------------------------
    void cancelPress();
    void handleIconTouchEnded();
};

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool RubyOverlay::init() {
    if (!CCLayer::init()) return false;

    m_winSize = CCDirector::get()->getWinSize();
    ignoreAnchorPointForPosition(false);
    setAnchorPoint({0.5f, 0.5f});
    setContentSize(m_winSize);
    setPosition({m_winSize.width * 0.5f, m_winSize.height * 0.5f});
    setTouchEnabled(true);

    m_backdrop = CCLayerColor::create({6, 3, 7, 0}, m_winSize.width, m_winSize.height);
    m_backdrop->setAnchorPoint({0.f, 0.f});
    m_backdrop->setPosition({0.f, 0.f});
    m_backdrop->setVisible(false);
    addChild(m_backdrop, 40);

    m_flashLayer = CCLayerColor::create({255, 72, 84, 0}, m_winSize.width, m_winSize.height);
    m_flashLayer->setAnchorPoint({0.f, 0.f});
    m_flashLayer->setPosition({0.f, 0.f});
    m_flashLayer->setVisible(false);
    addChild(m_flashLayer, 30);

    m_fadeLayer = CCLayerColor::create({6, 3, 8, 0}, m_winSize.width, m_winSize.height);
    m_fadeLayer->setAnchorPoint({0.f, 0.f});
    m_fadeLayer->setPosition({0.f, 0.f});
    m_fadeLayer->setVisible(false);
    addChild(m_fadeLayer, 200);

    m_hudDraw = CCDrawNode::create();
    addChild(m_hudDraw, 12);

    m_fxDraw = CCDrawNode::create();
    addChild(m_fxDraw, 60);

    m_root = CCNode::create();
    m_root->setContentSize({DW, DH});
    m_root->setAnchorPoint({0.f, 0.f});
    m_root->setVisible(false);
    addChild(m_root, 100);

    m_panel = cocos2d::CCNodeRGBA::create();
    m_panel->setContentSize({PW, PH});
    m_panel->setAnchorPoint({0.f, 0.f});
    m_panel->setPosition({(DW - PW) * 0.5f, (DH - PH) * 0.5f});
    m_root->addChild(m_panel);

    m_panelDraw = CCDrawNode::create();
    m_panel->addChild(m_panelDraw, 0);

    m_sweepDraw = CCDrawNode::create();
    m_panel->addChild(m_sweepDraw, 1);

    m_dynamic = CCNode::create();
    m_panel->addChild(m_dynamic, 2);

    m_titleGem = CCSprite::create("ruby-icon.png"_spr);
    if (m_titleGem) {
        m_titleGem->setScale(46.f / std::max(1.f, m_titleGem->getContentSize().width));
        m_titleGem->setPosition({42.f, PH - 38.f});
        m_panel->addChild(m_titleGem, 3);
    }

    m_searchInput = geode::TextInput::create(230.f, "Search features...", "bigFont.fnt");
    if (m_searchInput) {
        m_searchInput->setContentSize({230.f, 34.f});
        m_searchInput->hideBG();
        m_searchInput->setPlaceholderColor({255, 255, 255, 140});
        m_searchInput->setTextColor({255, 255, 255, 255});
        m_searchInput->setCaretColor({255, 110, 130, 255});
        m_searchInput->setSelectionColor({220, 44, 70, 120});
        m_searchInput->setAlignment(geode::Label::Alignment::Left);
        m_searchInput->setCommonFilter(geode::CommonFilter::Name);
        m_searchInput->setMaxCharCount(40);
        m_searchInput->setCallback([this](std::string const& value) {
            m_search = value;
            m_scrollRow = 0;
            if (m_state == State::Open) rebuildAll();
        });
        m_searchInput->setAnchorPoint({0.f, 0.5f});
        m_searchInput->setPosition({700.f, PH - 38.f});
        m_searchInput->setVisible(false);
        m_searchInput->setEnabled(false);
        m_panel->addChild(m_searchInput, 5);
    }

    m_toastDraw = CCDrawNode::create();
    m_toastDraw->setPosition({PW * 0.5f, 34.f});
    m_toastDraw->setVisible(false);
    m_panel->addChild(m_toastDraw, 8);

    m_toastLabel = geode::Label::create("", "bigFont.fnt");
    m_toastLabel->setAnchorPoint({0.5f, 0.5f});
    m_toastLabel->setPosition({PW * 0.5f, 34.f});
    m_toastLabel->setVisible(false);
    m_panel->addChild(m_toastLabel, 9);

    m_iconSprite = CCSprite::create("ruby-icon.png"_spr);
    if (m_iconSprite) {
        m_iconSprite->setAnchorPoint({0.5f, 0.5f});
        m_iconSprite->setVisible(false);
        addChild(m_iconSprite, 70);
    }

    m_scrollMemory.assign(Ruby::categories().size(), 0);
    m_lastCorner = Ruby::choice("ui-icon-corner");

    double savedX = Mod::get()->getSavedValue<double>("ui-icon-nx", -1.0);
    double savedY = Mod::get()->getSavedValue<double>("ui-icon-ny", -1.0);
    m_iconCustom = Mod::get()->getSavedValue<bool>("ui-icon-custom", false);
    if (savedX >= 0.0 && savedY >= 0.0 && m_iconCustom) {
        m_iconNX = static_cast<float>(savedX);
        m_iconNY = static_cast<float>(savedY);
    } else {
        applyIconCorner(false);
    }

    scheduleUpdate();
    updateWindow();
    return true;
}

void RubyOverlay::onEnter() {
    CCLayer::onEnter();
    CCMouseDispatcher::get()->addDelegate(this);
}

void RubyOverlay::onExit() {
    CCMouseDispatcher::get()->removeDelegate(this);
    CCLayer::onExit();
}

void RubyOverlay::registerWithTouchDispatcher() {
    CCTouchDispatcher::get()->addTargetedDelegate(this, -600, true);
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void RubyOverlay::toggleMenu() {
    if (m_state == State::Open || m_state == State::Opening) {
        closeMenu();
    } else {
        openMenu();
    }
}

void RubyOverlay::openMenu() {
    if (m_state == State::Open || m_state == State::Opening) return;
    auto const& cats = Ruby::categories();
    if (cats.empty()) return;

    m_onlyEnabled = Ruby::on("ui-enabled-filter");
    if (!Ruby::on("ui-remember-category")) {
        m_catIndex = 0;
    }
    m_catIndex = std::clamp(m_catIndex, 0, static_cast<int>(cats.size()) - 1);

    if (Ruby::on("ui-remember-category") && Ruby::on("ui-remember-scroll")) {
        m_scrollRow = m_scrollMemory[static_cast<size_t>(m_catIndex)];
    } else {
        m_scrollRow = 0;
    }

    clearSearch();

    m_iconSize = iconSizeSetting();
    CCPoint from{};
    if (m_iconSprite && m_iconSprite->isVisible()) {
        from = m_iconSprite->getPosition();
    } else if (iconAllowed()) {
        from = clampIconPos(iconBasePos());
    } else {
        // Desktop without the floating icon: open from the center of the screen.
        from = CCPoint{m_winSize.width * 0.5f, m_winSize.height * 0.5f};
    }
    m_openFromWorldX = from.x;
    m_openFromWorldY = from.y;
    m_iconDragPos = from;

    if (m_searchInput) m_searchInput->unfocus();

    m_confirmKey.clear();
    m_confirmTimer = 0.f;
    m_press = Press::None;
    m_pressedIndex = -1;
    m_pressedCat = -1;
    m_dragScroll = false;
    m_dragScrollbar = false;

    m_animDur = animDuration();
    m_animTime = 0.f;
    m_state = State::Opening;
    m_root->setVisible(true);
    updateRootTransform();
    rebuildAll();
}

void RubyOverlay::closeMenu() {
    if (m_state == State::Closed || m_state == State::Closing) return;
    if (m_searchInput) {
        m_searchInput->unfocus();
        m_searchInput->setVisible(false);
        m_searchInput->setEnabled(false);
    }
    if (Ruby::on("ui-remember-category") && Ruby::on("ui-remember-scroll") && !m_scrollMemory.empty()) {
        m_scrollMemory[static_cast<size_t>(std::clamp(m_catIndex, 0, static_cast<int>(m_scrollMemory.size()) - 1))] = m_scrollRow;
    }
    m_animDur = animDuration();
    m_animTime = 0.f;
    m_state = State::Closing;
    m_iconSize = iconSizeSetting();
    CCPoint from = iconAllowed()
        ? clampIconPos(m_iconVisualPos)
        : CCPoint{m_winSize.width * 0.5f, m_winSize.height * 0.5f};
    m_openFromWorldX = from.x;
    m_openFromWorldY = from.y;
    cancelPress();
}

void RubyOverlay::refreshFromConfig() {
    if (!m_panel) return;

    bool cornerChanged = false;
    int corner = Ruby::choice("ui-icon-corner");
    if (corner != m_lastCorner) {
        m_lastCorner = corner;
        cornerChanged = true;
    }
    if (cornerChanged && !m_iconCustom) {
        applyIconCorner(false);
    }

    if (!Ruby::on("ui-search-bar") && !m_search.empty()) {
        clearSearch();
    }

    refreshSearchInput();

    if (m_state == State::Open || m_state == State::Opening) {
        rebuildAll();
    }
}

void RubyOverlay::refreshSearchInput() {
    if (!m_searchInput) return;
    bool show = m_state == State::Open && Ruby::on("ui-search-bar");
    if (m_searchInput->isFocused() && !show) {
        m_searchInput->unfocus();
    }
    m_searchInput->setVisible(show);
    m_searchInput->setEnabled(show);
}

void RubyOverlay::clearSearch() {
    m_search.clear();
    if (m_searchInput) {
        m_searchInput->setString("", false);
        m_searchInput->unfocus();
    }
}

void RubyOverlay::applyIconCorner(bool force) {
    (void)force;
    int corner = Ruby::choice("ui-icon-corner");
    if (corner <= 0) {
        if (isMobile()) {
            m_iconNX = 0.90f;
            m_iconNY = 0.62f;
        } else {
            m_iconNX = 0.952f;
            m_iconNY = 0.60f;
        }
    } else if (corner == 1) {
        m_iconNX = 0.91f;
        m_iconNY = 0.82f;
    } else if (corner == 2) {
        m_iconNX = 0.09f;
        m_iconNY = 0.82f;
    } else if (corner == 3) {
        m_iconNX = 0.91f;
        m_iconNY = 0.18f;
    } else {
        m_iconNX = 0.09f;
        m_iconNY = 0.18f;
    }
    m_iconCustom = false;
    m_iconTouchActive = false;
    m_iconDragging = false;
    if (m_winSize.width > 0.f) {
        m_iconVisualPos = iconBasePos();
    }
    saveIconPos();
}

void RubyOverlay::selectCategory(int idx) {
    auto const& cats = Ruby::categories();
    if (idx < 0 || idx >= static_cast<int>(cats.size())) return;
    if (m_searchInput) m_searchInput->unfocus();

    bool rememberScroll = Ruby::on("ui-remember-scroll");
    if (rememberScroll && !m_scrollMemory.empty()) {
        m_scrollMemory[static_cast<size_t>(std::clamp(m_catIndex, 0, static_cast<int>(m_scrollMemory.size()) - 1))] = m_scrollRow;
    }
    m_catIndex = idx;
    if (rememberScroll && idx < static_cast<int>(m_scrollMemory.size())) {
        m_scrollRow = m_scrollMemory[static_cast<size_t>(idx)];
    } else if (Ruby::on("ui-reset-scroll")) {
        m_scrollRow = 0;
    }
    m_pressedIndex = -1;
    m_pressedCat = -1;
    rebuildAll();
}

// ---------------------------------------------------------------------------
// Toast
// ---------------------------------------------------------------------------

void RubyOverlay::showToast(std::string const& text, float seconds) {
    m_toastText = text;
    m_toastTimer = std::max(0.4f, seconds);
    if (!m_toastLabel || !m_toastDraw) return;

    m_toastLabel->setString(text.c_str());
    auto sz = m_toastLabel->getContentSize();
    float s = 12.f / std::max(1.f, sz.height);
    if (sz.width * s > 760.f) s = 760.f / std::max(1.f, sz.width);
    m_toastLabel->setScale(s);
    auto const& p = pal();
    m_toastLabel->setColor({255, 255, 255});
    m_toastLabel->setOpacity(255);
    m_toastLabel->setVisible(true);

    float w = std::min(830.f, sz.width * s + 44.f);
    m_toastDraw->clear();
    drawRRBorder(m_toastDraw, -w * 0.5f, -16.f, w, 32.f, 16.f,
                 withAlpha(p.deep, 232.f), withAlpha(p.light, 150.f * accentMul()), 1.4f);
    m_toastDraw->setVisible(true);
    updateToast(0.f);
}

void RubyOverlay::hideToast() {
    m_toastText.clear();
    m_toastTimer = 0.f;
    if (m_toastLabel) m_toastLabel->setVisible(false);
    if (m_toastDraw) {
        m_toastDraw->clear();
        m_toastDraw->setVisible(false);
    }
}

void RubyOverlay::updateToast(float dt) {
    (void)dt;
    if (m_toastTimer <= 0.f) {
        if (m_toastLabel && m_toastLabel->isVisible()) hideToast();
        return;
    }
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------

void RubyOverlay::resetTheme() {
    auto setTog = [](char const* k, bool v) {
        if (Ruby::on(k) != v) Ruby::setOn(k, v);
    };
    auto setChc = [](char const* k, int v) {
        if (Ruby::choice(k) != v) Ruby::setChoice(k, v);
    };
    setTog("ui-soft-shadow", true);
    setTog("ui-glass-rim", true);
    setTog("ui-accent-glow", true);
    setTog("ui-tile-glow", true);
    setTog("ui-liquid-sweep", true);
    setTog("ui-glass-noise", false);
    setChc("ui-theme", 0);
    setChc("ui-backdrop-dim", 1);
    setChc("ui-panel-opacity", 2);
    setChc("ui-corner", 2);
    setChc("ui-glass-tint", 1);
    setChc("ui-accent-intensity", 1);
    showToast("Theme restored to Ruby glass.");
}

void RubyOverlay::resetLayout() {
    auto setTog = [](char const* k, bool v) {
        if (Ruby::on(k) != v) Ruby::setOn(k, v);
    };
    auto setChc = [](char const* k, int v) {
        if (Ruby::choice(k) != v) Ruby::setChoice(k, v);
    };
    setChc("ui-scale", 2);
    setChc("ui-row-density", 1);
    setChc("ui-columns", 0);
    setChc("ui-icon-size", 2);
    setChc("ui-icon-opacity", 2);
    setChc("ui-icon-corner", 0);
    setTog("ui-snap-icon", true);
    setTog("ui-icon-float", true);
    setTog("ui-icon-pulse", true);
    setTog("ui-icon-halo", true);
    setTog("ui-icon-sparkle", true);
    setTog("ui-lock-icon", false);
    applyIconCorner(true);
    showToast("Layout restored.");
}

void RubyOverlay::resetAllMenu() {
    auto const& cats = Ruby::categories();
    for (auto const& c : cats) {
        if (c.key != "menu") continue;
        for (auto const& f : c.items) {
            if (f.type == FType::Toggle) {
                bool def = f.defaultIndex != 0;
                if (Ruby::on(f.key) != def) Ruby::setOn(f.key, def);
            } else if (f.type == FType::Choice) {
                if (Ruby::choice(f.key) != f.defaultIndex) Ruby::setChoice(f.key, f.defaultIndex);
            }
        }
    }
    clearSearch();
    m_onlyEnabled = Ruby::on("ui-enabled-filter");
    m_scrollRow = 0;
    applyIconCorner(true);
    showToast("All menu settings restored.");
}

void RubyOverlay::executeAction(FeatureDef const* f) {
    std::string msg;
    bool ok = RubyGame::runAction(f->key, msg);
    if (msg.empty()) msg = ok ? (f->name + " applied.") : (f->name + " failed.");
    showToast(msg, 2.4f);
    if (m_state == State::Open) rebuildAll();
}

void RubyOverlay::activateFeature(FeatureDef const* f) {
    if (!f) return;
    if (m_searchInput) m_searchInput->unfocus();

    if (f->key == "ui-close-menu") {
        closeMenu();
        return;
    }
    if (f->key == "ui-center-icon") {
        applyIconCorner(true);
        m_confirmKey.clear();
        m_confirmTimer = 0.f;
        showToast("Icon moved to the default corner.");
        return;
    }
    if (f->key == "ui-reset-theme") {
        m_confirmKey.clear();
        m_confirmTimer = 0.f;
        resetTheme();
        return;
    }
    if (f->key == "ui-reset-layout") {
        m_confirmKey.clear();
        m_confirmTimer = 0.f;
        resetLayout();
        return;
    }
    if (f->key == "ui-reset-all") {
        if (Ruby::on("ui-confirm-actions")) {
            if (m_confirmKey != f->key || m_confirmTimer <= 0.f) {
                m_confirmKey = f->key;
                m_confirmTimer = 2.6f;
                showToast("Tap again to confirm: Reset All Menu Settings", 2.6f);
                return;
            }
        }
        m_confirmKey.clear();
        m_confirmTimer = 0.f;
        resetAllMenu();
        return;
    }

    if (f->type == FType::Toggle) {
        bool next = !Ruby::on(f->key);
        Ruby::setOn(f->key, next);
        m_confirmKey.clear();
        m_confirmTimer = 0.f;
        showToast(f->name + (next ? ": ON" : ": OFF"), 1.7f);
        return;
    }

    if (f->type == FType::Choice) {
        int n = static_cast<int>(f->options.size());
        if (n <= 0) return;
        int next = (Ruby::choice(f->key) + 1) % n;
        Ruby::setChoice(f->key, next);
        m_confirmKey.clear();
        m_confirmTimer = 0.f;
        showToast(f->name + ": " + f->options[static_cast<size_t>(next)], 1.7f);
        return;
    }

    // Action
    if (f->dangerous && Ruby::on("ui-confirm-actions")) {
        if (m_confirmKey != f->key || m_confirmTimer <= 0.f) {
            m_confirmKey = f->key;
            m_confirmTimer = 2.6f;
            showToast("Tap again to confirm: " + f->name, 2.6f);
            return;
        }
    }
    m_confirmKey.clear();
    m_confirmTimer = 0.f;
    executeAction(f);
}

// ---------------------------------------------------------------------------
// Window / root transform
// ---------------------------------------------------------------------------

void RubyOverlay::updateWindow() {
    auto win = CCDirector::get()->getWinSize();
    if (win.width == m_winSize.width && win.height == m_winSize.height) return;
    m_winSize = win;
    setContentSize(win);
    setPosition({win.width * 0.5f, win.height * 0.5f});
    if (m_backdrop) {
        m_backdrop->setContentSize(win);
        m_backdrop->setPosition({0.f, 0.f});
    }
    if (m_flashLayer) {
        m_flashLayer->setContentSize(win);
        m_flashLayer->setPosition({0.f, 0.f});
    }
    if (m_fadeLayer) {
        m_fadeLayer->setContentSize(win);
        m_fadeLayer->setPosition({0.f, 0.f});
    }
    m_iconSize = iconSizeSetting();
    if (m_state == State::Open || m_state == State::Opening) {
        rebuildAll();
    }
}

void RubyOverlay::updateRootTransform() {
    float w = std::max(1.f, m_winSize.width);
    float h = std::max(1.f, m_winSize.height);
    float fit = std::min(w / DW, h / DH);
    static constexpr float scales[] = {0.80f, 0.90f, 1.0f, 1.10f, 1.20f};
    float ps = scales[std::clamp(Ruby::choice("ui-scale"), 0, 4)];
    m_rootScale = std::max(0.05f, fit * ps);
    m_rootPos = CCPoint{(w - DW * m_rootScale) * 0.5f, (h - DH * m_rootScale) * 0.5f};
    if (m_root) {
        m_root->setPosition(m_rootPos);
        m_root->setScale(m_rootScale);
    }
}

// ---------------------------------------------------------------------------
// Animations and per-frame updates
// ---------------------------------------------------------------------------

void RubyOverlay::update(float dt) {
    dt = std::clamp(dt, 0.f, 0.1f);
    m_time += dt;

    updateWindow();
    updateRootTransform();

    if (m_state == State::Opening) {
        m_animTime += dt;
        if (m_animTime >= m_animDur) {
            m_animTime = m_animDur;
            m_state = State::Open;
            refreshSearchInput();
            if (Ruby::on("ui-liquid-sweep")) {
                // first Open frame after animation; nothing extra needed
            }
        }
    } else if (m_state == State::Closing) {
        m_animTime += dt;
        if (m_animTime >= m_animDur) {
            m_animTime = m_animDur;
            m_state = State::Closed;
            if (m_root) m_root->setVisible(false);
            if (m_backdrop) m_backdrop->setVisible(false);
            if (m_fadeLayer) {
                m_fadeLayer->setVisible(false);
                m_fadeLayer->setOpacity(0);
            }
        }
    }

    updateAnimations(dt);
    updateIcon(dt);
    updateFx(dt);
    updateSweep(dt);

    if (m_confirmTimer > 0.f) {
        m_confirmTimer -= dt;
        if (m_confirmTimer <= 0.f) {
            m_confirmTimer = 0.f;
            m_confirmKey.clear();
        }
    }
    if (m_toastTimer > 0.f) {
        m_toastTimer -= dt;
        if (m_toastTimer <= 0.f) {
            hideToast();
        }
    }

    updateHud(dt);
}

void RubyOverlay::updateAnimations(float dt) {
    (void)dt;
    bool smooth = Ruby::on("ui-smooth-anim");
    bool bounce = Ruby::on("ui-open-bounce") && smooth;
    int style = std::clamp(Ruby::choice("ui-open-anim"), 0, 3);
    auto const& p = pal();
    float ai = accentMul();

    float pct = 0.f;
    if (m_state == State::Opening) {
        pct = m_animDur > 0.001f ? std::clamp(m_animTime / m_animDur, 0.f, 1.f) : 1.f;
    } else if (m_state == State::Closing) {
        pct = m_animDur > 0.001f ? std::clamp(m_animTime / m_animDur, 0.f, 1.f) : 1.f;
    }

    // Backdrop.
    if (m_backdrop) {
        static constexpr float dims[] = {0.20f, 0.35f, 0.50f, 0.65f, 0.80f};
        float dim = dims[std::clamp(Ruby::choice("ui-backdrop-dim"), 0, 4)];
        float factor = 1.f;
        if (m_state == State::Closed) factor = 0.f;
        else if (m_state == State::Opening) factor = (Ruby::on("ui-fade-backdrop") && smooth && m_animDur > 0.02f) ? easeOutCubic(pct) : 1.f;
        else if (m_state == State::Closing) factor = (Ruby::on("ui-fade-backdrop") && smooth && m_animDur > 0.02f) ? 1.f - easeOutCubic(pct) : 0.f;
        m_backdrop->setVisible(factor > 0.002f);
        m_backdrop->setOpacity(static_cast<GLubyte>(std::clamp(dim * 255.f * factor, 0.f, 255.f)));
    }

    // Panel. The anchored top-left corner is solved from the center position
    // so the glass grows out of the ruby icon and folds back into it.
    bool opening = m_state == State::Opening;
    bool closing = m_state == State::Closing;
    float baseX = (DW - PW) * 0.5f;
    float baseY = (DH - PH) * 0.5f;
    float centerX = baseX + PW * 0.5f;
    float centerY = baseY + PH * 0.5f;
    float posX = baseX;
    float posY = baseY;
    float scale = 1.f;
    float veil = 0.f;

    CCPoint iconDesign{
        (m_openFromWorldX - m_rootPos.x) / std::max(0.05f, m_rootScale),
        (m_openFromWorldY - m_rootPos.y) / std::max(0.05f, m_rootScale),
    };

    if (opening) {
        if (style == 0) {
            // Liquid: springy scale from the icon center to the panel center.
            float move = easeOutCubic(pct);
            float sc = bounce ? (0.56f + 0.44f * easeOutBack(pct)) : (0.76f + 0.24f * move);
            sc = std::max(0.05f, sc);
            float cx = iconDesign.x + (centerX - iconDesign.x) * move;
            float cy = iconDesign.y + (centerY - iconDesign.y) * move;
            posX = cx - PW * 0.5f * sc;
            posY = cy - PH * 0.5f * sc;
            scale = sc;
        } else if (style == 1) {
            // Zoom from the center.
            scale = bounce ? std::max(0.05f, 0.58f + 0.42f * easeOutBack(pct))
                           : (0.82f + 0.18f * easeOutCubic(pct));
            posX = centerX - PW * 0.5f * scale;
            posY = centerY - PH * 0.5f * scale;
        } else if (style == 2) {
            // Slide in from the right.
            float e = bounce ? easeOutBack(pct) : easeOutCubic(pct);
            posX = baseX + 190.f * (1.f - e);
            posY = baseY;
        } else {
            // Fade in from a dark veil.
            float e = easeOutCubic(pct);
            scale = 0.96f + 0.04f * e;
            posX = centerX - PW * 0.5f * scale;
            posY = centerY - PH * 0.5f * scale;
            if (smooth && m_animDur > 0.02f) {
                veil = 1.f - e;
            }
        }
    } else if (closing) {
        float e = easeInCubic(pct);
        if (style == 0) {
            // Liquid: collapse back into the icon while shrinking.
            float sc = std::max(0.05f, 0.56f + 0.44f * (1.f - e));
            float cx = centerX + (iconDesign.x - centerX) * e;
            float cy = centerY + (iconDesign.y - centerY) * e;
            posX = cx - PW * 0.5f * sc;
            posY = cy - PH * 0.5f * sc;
            scale = sc;
        } else if (style == 1) {
            scale = std::max(0.05f, 0.58f + 0.42f * (1.f - e));
            posX = centerX - PW * 0.5f * scale;
            posY = centerY - PH * 0.5f * scale;
        } else if (style == 2) {
            posX = baseX + 220.f * e;
            posY = baseY;
        } else {
            scale = 1.f - 0.06f * e;
            posX = centerX - PW * 0.5f * scale;
            posY = centerY - PH * 0.5f * scale - 18.f * e;
        }
    }

    if (m_panel) {
        m_panel->setPosition({posX, posY});
        m_panel->setScale(scale);
        m_panel->setOpacity(255);
    }

    if (m_fadeLayer) {
        if ((opening || closing) && veil > 0.003f) {
            m_fadeLayer->setVisible(true);
            m_fadeLayer->setColor({6, 3, 8});
            m_fadeLayer->setOpacity(static_cast<GLubyte>(std::clamp(veil * 255.f, 0.f, 255.f)));
        } else {
            m_fadeLayer->setVisible(false);
            m_fadeLayer->setOpacity(0);
        }
    }

    // Flash layer (noclip hit feedback).
    if (m_flashLayer) {
        float flash = RubyGame::getNoclipFlash();
        float a = 0.f;
        if (Ruby::on("noclip-flash") && flash > 0.f) {
            a = std::clamp(flash / 0.16f, 0.f, 1.f) * 118.f;
        }
        m_flashLayer->setColor({p.light.r, p.light.g, p.light.b});
        m_flashLayer->setVisible(a > 0.5f);
        m_flashLayer->setOpacity(static_cast<GLubyte>(std::clamp(a, 0.f, 255.f)));
    }

    (void)ai;
}

void RubyOverlay::updateIcon(float dt) {
    if (!m_iconSprite) return;

    m_iconSize = iconSizeSetting();
    float baseSpriteW = m_iconSize * 1.20f;
    float baseScale = baseSpriteW / std::max(1.f, m_iconSprite->getContentSize().width);

    if (!m_iconTouchActive) {
        m_iconPressAnim += (1.f - m_iconPressAnim) * std::clamp(dt * 16.f, 0.f, 1.f);
        if (std::abs(m_iconPressAnim - 1.f) < 0.002f) m_iconPressAnim = 1.f;
    }

    bool allowed = iconAllowed();
    bool open = m_state == State::Open || m_state == State::Opening;
    float opacityFactor = 1.f;
    bool visible = allowed && !open;

    CCPoint pos = iconBasePos();
    if (m_state == State::Closed && !m_iconTouchActive && Ruby::on("ui-icon-float")) {
        float bob = std::sin(m_time * 1.9f) * std::min(3.6f, m_iconSize * 0.055f);
        pos.y += bob;
    }
    if (m_iconTouchActive) {
        pos = m_iconDragPos;
    }
    if (!m_iconTouchActive) {
        m_iconVisualPos = pos;
    }

    if (m_state == State::Closing) {
        float pct = m_animDur > 0.001f ? std::clamp(m_animTime / m_animDur, 0.f, 1.f) : 1.f;
        opacityFactor = Ruby::on("ui-smooth-anim") && Ruby::on("ui-fade-backdrop") ? pct : 1.f;
        if (opacityFactor <= 0.01f) visible = false;
    } else if (m_state == State::Opening) {
        visible = false;
    }

    if (!allowed) visible = false;

    static constexpr float opacities[] = {0.55f, 0.70f, 0.85f, 1.0f};
    float baseOpacity = opacities[std::clamp(Ruby::choice("ui-icon-opacity"), 0, 3)];
    float alpha = 255.f * baseOpacity * opacityFactor;

    // Press pulse (1.0 -> subtle wobble).
    float pressScale = 1.f;
    if (Ruby::on("ui-icon-pulse")) {
        pressScale = m_iconPressAnim;
    }

    m_iconSprite->setVisible(visible);
    m_iconSprite->setPosition(pos);
    m_iconSprite->setScale(baseScale * pressScale);
    m_iconSprite->setOpacity(static_cast<GLubyte>(std::clamp(alpha, 0.f, 255.f)));
    m_iconSprite->setRotation(-6.f * (1.f - m_iconPressAnim));
}

void RubyOverlay::updateFx(float dt) {
    (void)dt;
    if (!m_fxDraw) return;
    m_fxDraw->clear();

    auto const& p = pal();
    float ai = accentMul();

    // Opening ring burst from the ruby icon.
    if (m_state == State::Opening && Ruby::on("ui-open-ring") && Ruby::on("ui-smooth-anim") && m_animDur > 0.02f) {
        float pct = std::clamp(m_animTime / m_animDur, 0.f, 1.f);
        float maxR = std::hypot(m_winSize.width, m_winSize.height) * 0.46f;
        CCPoint center{m_openFromWorldX, m_openFromWorldY};
        for (int i = 0; i < 3; ++i) {
            float delay = i * 0.10f;
            float span = 1.f - 0.20f;
            float q = std::clamp((pct - delay) / span, 0.f, 1.f);
            if (q <= 0.f || q >= 1.f) continue;
            float r = m_iconSize * 0.48f + easeOutCubic(q) * maxR;
            float a = (1.f - q);
            a = a * a * 170.f * ai;
            m_fxDraw->drawCircle(center, r, {0.f, 0.f, 0.f, 0.f}, 2.6f - 1.4f * q, cf(withAlpha(p.accent, a)), 56);
            m_fxDraw->drawCircle(center, r + 5.f, {0.f, 0.f, 0.f, 0.f}, 1.2f, cf(withAlpha(p.light, a * 0.55f)), 56);
        }
    }

    // Icon halo and sparkles while the menu is closed.
    if (m_state == State::Closed && iconAllowed() && m_iconSprite && m_iconSprite->isVisible()) {
        CCPoint pos = m_iconSprite->getPosition();
        float size = m_iconSize;
        if (Ruby::on("ui-icon-halo")) {
            for (int i = 0; i < 3; ++i) {
                float pulse = 1.f + std::sin(m_time * 1.8f + i * 1.3f) * 0.03f;
                float r = size * (0.62f + i * 0.13f) * pulse;
                float a = (i == 0 ? 20.f : (i == 1 ? 12.f : 7.f)) * ai;
                m_fxDraw->drawDot(pos, r, cf(withAlpha(p.accent, a)));
            }
        }
        if (Ruby::on("ui-icon-sparkle")) {
            float orbit = size * 0.68f;
            for (int i = 0; i < 3; ++i) {
                float ang = m_time * 0.9f + i * 2.0944f;
                float tw = 0.55f + 0.45f * std::sin(m_time * 2.6f + i * 1.9f);
                CCPoint sp{pos.x + std::cos(ang) * orbit, pos.y + std::sin(ang) * orbit * 0.8f};
                float rad = 1.4f + 1.3f * tw;
                m_fxDraw->drawDot(sp, rad, cf(withAlpha(p.light, 150.f * tw + 50.f)));
                m_fxDraw->drawDot(sp, rad * 2.2f, cf(withAlpha(p.light, 28.f * tw)));
            }
        }
    }
}

void RubyOverlay::updateSweep(float dt) {
    (void)dt;
    if (!m_sweepDraw) return;
    m_sweepDraw->clear();
    if (!(m_state == State::Open || m_state == State::Opening)) return;
    if (!Ruby::on("ui-liquid-sweep")) return;

    auto const& p = pal();
    float ai = accentMul();
    float span = PW * 0.5f - 110.f;
    float x = PW * 0.5f + std::sin(m_time * 0.62f) * span;
    drawRR(m_sweepDraw, x - 120.f, PH - 12.f, 240.f, 8.f, 4.f, withAlpha(p.accent, 22.f * ai));
    drawRR(m_sweepDraw, x - 86.f, PH - 9.5f, 172.f, 3.4f, 1.7f, withAlpha(p.light, 78.f * ai + 40.f));
    drawRR(m_sweepDraw, x - 16.f, PH - 10.4f, 32.f, 5.2f, 2.6f, {255, 255, 255, 150});
}

// ---------------------------------------------------------------------------
// Hit testing helpers
// ---------------------------------------------------------------------------

bool RubyOverlay::inChip(CCPoint const& local) const {
    return local.x >= 964.f && local.x <= 1096.f && local.y >= PH - 122.f && local.y <= PH - 92.f;
}

bool RubyOverlay::inClose(CCPoint const& local) const {
    float dx = local.x - (PW - 38.f);
    float dy = local.y - (PH - 38.f);
    return dx * dx + dy * dy <= 24.f * 24.f;
}

bool RubyOverlay::inSearch(CCPoint const& local) const {
    return local.x >= 690.f && local.x <= 940.f && local.y >= PH - 56.f && local.y <= PH - 22.f;
}

int RubyOverlay::hitCategory(CCPoint const& local) const {
    if (local.x < 24.f || local.x > 220.f || local.y < 24.f || local.y > PH - 86.f) return -1;
    auto const& cats = Ruby::categories();
    int i = static_cast<int>(std::llround((catY(0) - local.y) / 40.f));
    if (i < 0 || i >= static_cast<int>(cats.size())) return -1;
    if (std::abs(local.y - catY(i)) > 20.f) return -1;
    return i;
}

int RubyOverlay::cardIndexAt(CCPoint const& local) const {
    if (local.x < CONTENT_X || local.x > PW - 24.f || local.y < VIEW_BOTTOM || local.y > VIEW_TOP) return -1;
    int cols = getColumns();
    float cardH = getCardHeight();
    float gap = getRowGap();
    float pitch = cardH + gap;
    float cardW = getCardWidth(cols);
    int row = static_cast<int>(std::floor((VIEW_TOP - local.y) / pitch));
    if (row < 0 || row > getVisibleRows() - 1) return -1;
    float cardTop = VIEW_TOP - row * pitch;
    float cardBottom = cardTop - cardH;
    if (local.y > cardTop + 0.01f || local.y < cardBottom) return -1;
    int col = static_cast<int>(std::floor((local.x - CONTENT_X) / (cardW + COL_GAP)));
    if (col < 0 || col >= cols) return -1;
    float colStart = CONTENT_X + col * (cardW + COL_GAP);
    if (local.x > colStart + cardW) return -1;
    int rowIdx = m_scrollRow + row;
    if (rowIdx < 0) return -1;
    int idx = rowIdx * cols + col;
    if (idx < 0 || idx >= static_cast<int>(m_filtered.size())) return -1;
    return idx;
}

bool RubyOverlay::inScrollbar(CCPoint const& local) const {
    if (m_filtered.empty()) return false;
    if (totalRows() <= getVisibleRows()) return false;
    return local.x >= PW - 32.f && local.x <= PW - 8.f && local.y >= VIEW_BOTTOM - 4.f && local.y <= VIEW_TOP + 4.f;
}

int RubyOverlay::scrollbarRow(CCPoint const& local) const {
    int maxRow = maxScrollRow();
    if (maxRow <= 0) return 0;
    float t = std::clamp((local.y - VIEW_BOTTOM) / std::max(1.f, VIEW_TOP - VIEW_BOTTOM), 0.f, 1.f);
    return std::clamp(static_cast<int>(std::lround(t * maxRow)), 0, maxRow);
}

void RubyOverlay::scrollToRow(int row) {
    int clamped = std::clamp(row, 0, maxScrollRow());
    if (clamped == m_scrollRow) return;
    if (m_searchInput) m_searchInput->unfocus();
    m_scrollRow = clamped;
    m_pressedIndex = -1;
    if (m_state == State::Open) rebuildAll();
}

// ---------------------------------------------------------------------------
// Rebuild drawing
// ---------------------------------------------------------------------------

void RubyOverlay::rebuildAll() {
    if (!m_panelDraw || !m_dynamic) return;
    auto const& cats = Ruby::categories();
    if (cats.empty()) return;

    auto const& p = pal();
    float ai = accentMul();
    auto accent = p.accent;
    auto light = p.light;
    auto deep = p.deep;

    m_catIndex = std::clamp(m_catIndex, 0, static_cast<int>(cats.size()) - 1);
    int R = static_cast<int>(std::lround(panelRadius()));
    float tileR = tileRadius();

    // ---- Filtering --------------------------------------------------------
    bool searching = !trim(m_search).empty();
    auto tokens = splitTokens(lower(trim(m_search)));
    m_filtered.clear();

    auto matches = [&](FeatureDef const& f) -> bool {
        if (searching) {
            std::string hay = lower(f.name + " " + f.desc + " " + f.key);
            for (auto const& t : tokens) {
                if (hay.find(t) == std::string::npos) return false;
            }
        }
        if (m_onlyEnabled && !isActiveFeature(f)) return false;
        return true;
    };

    if (searching && !Ruby::on("ui-scope-search")) {
        for (auto const& c : cats) {
            for (auto const& f : c.items) {
                if (matches(f)) m_filtered.push_back(&f);
            }
        }
    } else {
        for (auto const& f : cats[static_cast<size_t>(m_catIndex)].items) {
            if (matches(f)) m_filtered.push_back(&f);
        }
    }

    if (Ruby::on("ui-sort-enabled")) {
        std::stable_sort(m_filtered.begin(), m_filtered.end(), [](FeatureDef const* a, FeatureDef const* b) {
            return isActiveFeature(*a) && !isActiveFeature(*b);
        });
    }

    int cols = getColumns();
    float cardW = getCardWidth(cols);
    float cardH = getCardHeight();
    float gap = getRowGap();
    float pitch = cardH + gap;
    int visibleRows = getVisibleRows();
    int rows = totalRows();
    int maxRow = std::max(0, rows - visibleRows);
    m_scrollRow = std::clamp(m_scrollRow, 0, maxRow);

    // ---- Clear ------------------------------------------------------------
    m_panelDraw->clear();
    m_dynamic->removeAllChildren();

    // ---- Panel glass ------------------------------------------------------
    if (Ruby::on("ui-soft-shadow")) {
        for (int i = 0; i < 4; ++i) {
            float grow = 8.f + i * 7.f;
            float off = 4.f + i * 2.5f;
            drawRR(m_panelDraw, -grow, -off - grow * 0.4f, PW + grow * 2.f, PH + grow * 2.f,
                   static_cast<float>(R) + grow, {0, 0, 0, static_cast<GLubyte>(34 - i * 6)});
        }
    }
    if (Ruby::on("ui-accent-glow")) {
        drawRR(m_panelDraw, -7.f, -7.f, PW + 14.f, PH + 14.f, static_cast<float>(R) + 7.f,
               withAlpha(accent, 26.f * ai));
        drawRR(m_panelDraw, -3.f, -3.f, PW + 6.f, PH + 6.f, static_cast<float>(R) + 3.f,
               withAlpha(accent, 40.f * ai));
    }

    static constexpr int panelAlphas[] = {150, 180, 205, 228, 246};
    int panelAlpha = panelAlphas[std::clamp(Ruby::choice("ui-panel-opacity"), 0, 4)];
    float tint = 1.0f + std::clamp(Ruby::choice("ui-glass-tint"), 0, 3) * 0.55f;
    ccColor3B glassTint{
        static_cast<GLubyte>(std::clamp(12 + 22 * tint, 0.f, 255.f)),
        static_cast<GLubyte>(std::clamp(8 + 5 * tint, 0.f, 255.f)),
        static_cast<GLubyte>(std::clamp(12 + 9 * tint, 0.f, 255.f)),
    };
    ccColor4B glassFill{glassTint.r, glassTint.g, glassTint.b, static_cast<GLubyte>(panelAlpha)};

    if (Ruby::on("ui-glass-rim")) {
        ccColor3B rim = blend(accent, {255, 255, 255}, 0.28f);
        drawRR(m_panelDraw, 0.f, 0.f, PW, PH, static_cast<float>(R), withAlpha(rim, 105.f * ai + 45.f));
        drawRR(m_panelDraw, 1.6f, 1.6f, PW - 3.2f, PH - 3.2f, static_cast<float>(R) - 1.6f, glassFill);
    } else {
        drawRR(m_panelDraw, 0.f, 0.f, PW, PH, static_cast<float>(R), glassFill);
    }

    // Glass top sheen and header divider.
    drawRR(m_panelDraw, 14.f, PH - 64.f, PW - 28.f, 48.f, std::max(4.f, static_cast<float>(R) - 10.f), {255, 255, 255, 9});
    drawRR(m_panelDraw, 24.f, PH - 80.f, PW - 48.f, 1.2f, 0.6f, {255, 255, 255, 28});
    drawRR(m_panelDraw, 24.f, PH - 79.4f, PW - 48.f, 1.0f, 0.5f, withAlpha(accent, 34.f * ai));

    if (Ruby::on("ui-glass-noise")) {
        for (int i = 0; i < 46; ++i) {
            float nx = 26.f + std::fmod(static_cast<float>(i * 197 + 53), PW - 52.f);
            float ny = 26.f + std::fmod(static_cast<float>(i * 331 + 97), PH - 52.f);
            m_panelDraw->drawDot({nx, ny}, 1.1f, cf(ccColor4B{255, 255, 255, 9}));
        }
    }

    // Subtle inner top border.
    if (Ruby::on("ui-glass-rim")) {
        drawRR(m_panelDraw, 10.f, PH - 2.2f, PW - 20.f, 1.2f, 0.6f, {255, 255, 255, 35});
    }

    // ---- Sidebar ----------------------------------------------------------
    float sideH = PH - 112.f;
    drawRRBorder(m_panelDraw, 24.f, 24.f, 196.f, sideH, std::min(tileR + 4.f, 20.f),
                 {255, 255, 255, 13}, {255, 255, 255, 24}, 1.2f);

    int activeTotal = 0;
    if (Ruby::on("ui-show-count")) {
        for (auto const& c : cats) {
            for (auto const& f : c.items) {
                if (isActiveFeature(f)) ++activeTotal;
            }
        }
    }

    bool showDots = Ruby::on("ui-category-dots");
    bool showCount = Ruby::on("ui-show-count");

    for (int i = 0; i < static_cast<int>(cats.size()); ++i) {
        float cy = catY(i);
        bool selected = i == m_catIndex;
        bool hoveredPress = selected || i == m_pressedCat;
        if (selected) {
            drawRR(m_panelDraw, 31.f, cy - 20.f, 182.f, 40.f, 14.f, withAlpha(accent, 70.f * ai + 22.f));
            drawRRBorder(m_panelDraw, 32.f, cy - 19.f, 180.f, 38.f, 14.f,
                         {0, 0, 0, 0}, withAlpha(accent, 190.f * ai + 35.f), 1.2f);
            drawRR(m_panelDraw, 34.f, cy - 10.f, 3.2f, 20.f, 1.6f, withAlpha(light, 235.f));
        } else if (hoveredPress) {
            drawRR(m_panelDraw, 32.f, cy - 19.f, 180.f, 38.f, 14.f, {255, 255, 255, 16});
        }
        if (showDots) {
            float dotX = 50.f;
            m_panelDraw->drawDot({dotX, cy}, selected ? 3.4f : 2.5f,
                                 cf(selected ? withAlpha(light, 255.f) : ccColor4B{255, 255, 255, 92}));
            if (selected) {
                m_panelDraw->drawDot({dotX, cy}, 6.5f, cf(withAlpha(accent, 46.f)));
            }
        }
        float labelX = showDots ? 64.f : 46.f;
        float labelMax = showCount ? 104.f : 142.f;
        addText(m_dynamic, cats[static_cast<size_t>(i)].name, {labelX, cy}, 14.5f,
                selected ? ccColor4B{255, 255, 255, 255} : ccColor4B{255, 255, 255, 196}, 0.f, 0.5f, labelMax);
        if (showCount) {
            addText(m_dynamic, std::to_string(cats[static_cast<size_t>(i)].items.size()), {204.f, cy}, 9.5f,
                    selected ? withAlpha(light, 235.f) : ccColor4B{255, 255, 255, 128}, 1.f, 0.5f, 28.f);
        }
    }

    // Sidebar stat card.
    drawRRBorder(m_panelDraw, 34.f, 34.f, 176.f, 86.f, 14.f, withAlpha(deep, 120.f),
                 withAlpha(accent, 95.f * ai + 30.f), 1.1f);
    addText(m_dynamic, "RUBY LITE", {46.f, 101.f}, 9.f, withAlpha(light, 240.f), 0.f, 0.5f, 100.f);
    addText(m_dynamic, "ACTIVE FEATURES", {46.f, 86.f}, 7.8f, {255, 255, 255, 150}, 0.f, 0.5f, 130.f);
    addText(m_dynamic, std::to_string(activeTotal) + " / " + std::to_string(Ruby::featureCount()),
            {46.f, 67.f}, 16.f, {255, 255, 255, 255}, 0.f, 0.5f, 150.f);
    addText(m_dynamic, "Geode 6.1  /  GD 2.2091", {46.f, 48.f}, 7.4f, {255, 255, 255, 132}, 0.f, 0.5f, 150.f);

    // ---- Header -----------------------------------------------------------
    addText(m_dynamic, "Ruby Lite", {68.f, PH - 38.f}, 27.f, {255, 255, 255, 255}, 0.f, 0.5f, 132.f);
    if (Ruby::on("ui-version-pill")) {
        drawRRBorder(m_panelDraw, 202.f, PH - 49.f, 64.f, 22.f, 11.f, withAlpha(accent, 74.f * ai + 20.f),
                     withAlpha(light, 130.f * ai + 30.f), 1.1f);
        addText(m_dynamic, kVersion, {234.f, PH - 38.f}, 9.2f, withAlpha({255, 255, 255}, 240.f), 0.5f, 0.5f, 58.f);
    }

    bool searchVisible = Ruby::on("ui-search-bar");
    if (searchVisible) {
        drawRRBorder(m_panelDraw, 690.f, PH - 56.f, 250.f, 34.f, 17.f, {255, 255, 255, 22},
                     searching ? withAlpha(accent, 190.f * ai + 30.f) : ccColor4B{255, 255, 255, 48}, 1.2f);
        if (searching) {
            drawRR(m_panelDraw, 698.f, PH - 51.f, 234.f, 24.f, 12.f, withAlpha(accent, 24.f * ai));
        }
    }

    drawRRBorder(m_panelDraw, PW - 56.f, PH - 56.f, 36.f, 36.f, 18.f, {255, 255, 255, 22},
                 {255, 255, 255, 56}, 1.2f);
    addText(m_dynamic, "X", {PW - 38.f, PH - 39.f}, 12.f, {255, 255, 255, 225}, 0.5f, 0.5f);

    // ---- Content heading --------------------------------------------------
    std::string heading = (searching && !Ruby::on("ui-scope-search")) ? "Search Results" : cats[static_cast<size_t>(m_catIndex)].name;
    auto* headingLabel = addText(m_dynamic, heading, {CONTENT_X, PH - 108.f}, 19.f, {255, 255, 255, 250}, 0.f, 0.5f, 300.f);
    float headingEnd = CONTENT_X + 80.f;
    if (headingLabel) {
        headingEnd = CONTENT_X + headingLabel->getContentSize().width * headingLabel->getScale();
    }
    if (showCount) {
        std::string sub = std::to_string(m_filtered.size()) + (m_filtered.size() == 1 ? " feature" : " features");
        if (searching && !trim(m_search).empty()) {
            sub = "for \"" + shorten(m_search, 18) + "\"  -  " + sub;
        }
        addText(m_dynamic, sub, {std::min(headingEnd + 12.f, 760.f), PH - 108.f}, 10.5f,
                {255, 255, 255, 150}, 0.f, 0.5f, 330.f);
    }

    // Enabled-only chip.
    drawRRBorder(m_panelDraw, 964.f, PH - 122.f, 132.f, 30.f, 15.f,
                 m_onlyEnabled ? withAlpha(accent, 92.f * ai + 25.f) : ccColor4B{255, 255, 255, 16},
                 m_onlyEnabled ? withAlpha(light, 190.f * ai + 30.f) : ccColor4B{255, 255, 255, 40}, 1.2f);
    m_panelDraw->drawDot({979.f, PH - 107.f}, 3.2f,
                         cf(m_onlyEnabled ? withAlpha(light, 255.f) : ccColor4B{255, 255, 255, 84}));
    addText(m_dynamic, "ENABLED ONLY", {994.f, PH - 107.f}, 8.6f,
            m_onlyEnabled ? ccColor4B{255, 255, 255, 250} : ccColor4B{255, 255, 255, 172}, 0.f, 0.5f, 94.f);

    // Top/bottom viewport fade hints (thin, non-intrusive).
    (void)headingEnd;

    // ---- Tiles ------------------------------------------------------------
    for (int r = 0; r < visibleRows; ++r) {
        int rowIdx = m_scrollRow + r;
        float cardTop = VIEW_TOP - r * pitch;
        float cardY = cardTop - cardH;
        for (int c = 0; c < cols; ++c) {
            int idx = rowIdx * cols + c;
            if (idx < 0 || idx >= static_cast<int>(m_filtered.size())) continue;
            FeatureDef const* f = m_filtered[static_cast<size_t>(idx)];
            float cardX = CONTENT_X + c * (cardW + COL_GAP);
            float cy = cardY + cardH * 0.5f;
            float cr = std::min(tileR, cardH * 0.5f);
            bool active = isActiveFeature(*f);
            bool pressed = (m_pressedIndex == idx && !m_dragScroll);

            ccColor4B fill{};
            ccColor4B border{};
            if (f->type == FType::Action) {
                float a = (pressed ? 255.f : 228.f) * (0.86f + 0.14f * ai);
                fill = {accent.r, accent.g, accent.b, static_cast<GLubyte>(std::clamp(a, 0.f, 255.f))};
                if (pressed) fill = {static_cast<GLubyte>(std::min(255, accent.r + 32)), static_cast<GLubyte>(std::min(255, accent.g + 32)), static_cast<GLubyte>(std::min(255, accent.b + 32)), 248};
                border = {255, 255, 255, static_cast<GLubyte>(pressed ? 130 : 88)};
                if (Ruby::on("ui-tile-glow")) {
                    drawRR(m_panelDraw, cardX - 2.f, cardY - 2.f, cardW + 4.f, cardH + 4.f, cr + 2.f, withAlpha(accent, 34.f * ai));
                }
            } else if (active) {
                ccColor3B base = blend({20, 10, 14}, accent, 0.28f);
                fill = {base.r, base.g, base.b, static_cast<GLubyte>(pressed ? 212 : 186)};
                border = withAlpha(accent, (pressed ? 235.f : 165.f) * ai + 35.f);
                if (Ruby::on("ui-tile-glow")) {
                    drawRR(m_panelDraw, cardX - 2.5f, cardY - 2.5f, cardW + 5.f, cardH + 5.f, cr + 2.5f, withAlpha(accent, 26.f * ai));
                }
            } else {
                fill = pressed ? ccColor4B{255, 255, 255, 48} : ccColor4B{255, 255, 255, 18};
                border = pressed ? ccColor4B{255, 255, 255, 96} : ccColor4B{255, 255, 255, 36};
            }
            if (pressed && f->type != FType::Action) {
                fill.r = static_cast<GLubyte>(std::min(255, fill.r + 16));
                fill.g = static_cast<GLubyte>(std::min(255, fill.g + 16));
                fill.b = static_cast<GLubyte>(std::min(255, fill.b + 16));
                fill.a = static_cast<GLubyte>(std::min(255, fill.a + 28));
            }
            drawRRBorder(m_panelDraw, cardX, cardY, cardW, cardH, cr, fill, border, 1.4f);

            if (f->type == FType::Action) {
                // Right chevron.
                float ax = cardX + cardW - 26.f;
                m_panelDraw->drawSegment({ax - 3.f, cy + 5.f}, {ax + 2.f, cy}, 1.5f, cf(ccColor4B{255, 255, 255, 215}));
                m_panelDraw->drawSegment({ax + 2.f, cy}, {ax - 3.f, cy - 5.f}, 1.5f, cf(ccColor4B{255, 255, 255, 215}));
                addText(m_dynamic, f->name, {cardX + 16.f, cy}, 13.5f, {255, 255, 255, 255}, 0.f, 0.5f, cardW - 58.f);
            } else if (f->type == FType::Choice) {
                // Value pill.
                float pillW = 102.f;
                float pillH = 24.f;
                float px = cardX + cardW - pillW - 14.f;
                drawRRBorder(m_panelDraw, px, cy - pillH * 0.5f, pillW, pillH, pillH * 0.5f,
                             withAlpha(accent, 46.f * ai + 14.f), withAlpha(accent, 96.f * ai + 26.f), 1.1f);
                int ch = Ruby::choice(f->key);
                std::string val = (ch >= 0 && ch < static_cast<int>(f->options.size())) ? f->options[static_cast<size_t>(ch)] : "?";
                addText(m_dynamic, val, {px + pillW - 24.f, cy}, 10.5f, withAlpha(light, 250.f), 1.f, 0.5f, pillW - 38.f);
                float vx = px + pillW - 16.f;
                m_panelDraw->drawSegment({vx - 3.2f, cy + 1.6f}, {vx, cy - 1.8f}, 1.3f, cf(withAlpha(light, 225.f)));
                m_panelDraw->drawSegment({vx, cy - 1.8f}, {vx + 3.2f, cy + 1.6f}, 1.3f, cf(withAlpha(light, 225.f)));
                addText(m_dynamic, f->name, {cardX + 16.f, cy}, 13.5f, {255, 255, 255, 250}, 0.f, 0.5f, cardW - pillW - 48.f);
            } else {
                bool on = Ruby::on(f->key);
                float trackW = 46.f;
                float trackH = 26.f;
                float tx = cardX + cardW - trackW - 16.f;
                float ty = cy - trackH * 0.5f;
                if (on) {
                    drawRRBorder(m_panelDraw, tx, ty, trackW, trackH, 13.f, withAlpha(accent, 215.f),
                                 withAlpha(light, 165.f * ai + 40.f), 1.2f);
                } else {
                    drawRRBorder(m_panelDraw, tx, ty, trackW, trackH, 13.f, {255, 255, 255, 26},
                                 {255, 255, 255, 46}, 1.2f);
                }
                float knobX = tx + (on ? 33.f : 13.f);
                m_panelDraw->drawDot({knobX, cy}, 9.2f, on ? ccColor4F{1.f, 0.96f, 0.97f, 1.f} : ccColor4F{0.86f, 0.83f, 0.85f, 0.92f});
                if (on) {
                    m_panelDraw->drawDot({knobX, cy}, 3.2f, cf(withAlpha(accent, 230.f)));
                }
                addText(m_dynamic, f->name, {cardX + 16.f, cy}, 13.5f,
                        on ? ccColor4B{255, 255, 255, 255} : ccColor4B{255, 255, 255, 242}, 0.f, 0.5f, cardW - 92.f);
            }
        }
    }

    // ---- Empty state ------------------------------------------------------
    if (m_filtered.empty()) {
        float ecx = CONTENT_X + CONTENT_W * 0.5f;
        float ecy = (VIEW_TOP + VIEW_BOTTOM) * 0.5f;
        m_panelDraw->drawDot({ecx, ecy + 26.f}, 19.f, cf(withAlpha(accent, 30.f * ai)));
        // Small diamond icon.
        CCPoint diamond[4] = {{ecx, ecy + 38.f}, {ecx + 13.f, ecy + 26.f}, {ecx, ecy + 14.f}, {ecx - 13.f, ecy + 26.f}};
        m_panelDraw->drawPolygon(diamond, 4, cf(withAlpha(accent, 150.f)), 1.4f, cf(withAlpha(light, 225.f)));
        addText(m_dynamic, "No features match.", {ecx, ecy - 8.f}, 17.f, {255, 255, 255, 225}, 0.5f, 0.5f, 420.f);
        addText(m_dynamic, "Try another word, or clear the search and the Enabled Only filter.", {ecx, ecy - 34.f},
                10.2f, {255, 255, 255, 150}, 0.5f, 0.5f, 560.f);
    }

    // ---- Scrollbar --------------------------------------------------------
    if (Ruby::on("ui-scrollbar") && rows > visibleRows && !m_filtered.empty()) {
        float trackX = PW - 19.f;
        float trackW = 5.f;
        float trackH = VIEW_TOP - VIEW_BOTTOM;
        drawRR(m_panelDraw, trackX, VIEW_BOTTOM, trackW, trackH, 2.5f, {255, 255, 255, 26});
        float thumbH = std::max(34.f, trackH * static_cast<float>(visibleRows) / static_cast<float>(std::max(1, rows)));
        float t = maxRow > 0 ? static_cast<float>(m_scrollRow) / static_cast<float>(maxRow) : 0.f;
        float thumbY = VIEW_BOTTOM + (trackH - thumbH) * t;
        drawRR(m_panelDraw, trackX, thumbY, trackW, thumbH, 2.5f, withAlpha(light, 235.f));
    }

    // ---- Footer -----------------------------------------------------------
    if (Ruby::on("ui-tab-hint")) {
        std::string hint;
        if (isMobile()) {
            hint = "Tap X or outside to close     /     Drag the icon to move it";
        } else {
            std::string key = "Tab";
            auto binds = Mod::get()->getSettingValue<std::vector<geode::Keybind>>("open-menu-keybind");
            if (!binds.empty()) key = binds.front().toString();
            hint = key + "  Close";
            if (Ruby::on("ui-desktop-icon")) {
                hint += "     /     Drag the ruby icon to move it";
            }
        }
        addText(m_dynamic, hint, {CONTENT_X, 29.f}, 9.2f, {255, 255, 255, 142}, 0.f, 0.5f, 560.f);
    }
    if (showCount) {
        std::string right;
        if (m_filtered.empty()) {
            right = "No features";
        } else {
            int first = m_scrollRow * cols + 1;
            int last = std::min(static_cast<int>(m_filtered.size()), (m_scrollRow + visibleRows) * cols);
            right = "Showing " + std::to_string(first) + " - " + std::to_string(last) + " of " + std::to_string(m_filtered.size());
        }
        addText(m_dynamic, right, {PW - 28.f, 29.f}, 9.2f, {255, 255, 255, 142}, 1.f, 0.5f, 260.f);
    }

    refreshSearchInput();
    (void)gap;
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------

geode::Label* RubyOverlay::getHudLabel(std::string const& key, bool shadow) {
    auto& map = shadow ? m_hudShadows : m_hudLabels;
    auto it = map.find(key);
    if (it != map.end()) return it->second;
    auto* l = geode::Label::create("", "chatFont.fnt");
    if (!l) return nullptr;
    l->setAnchorPoint({0.f, 0.5f});
    l->setColor(shadow ? ccColor3B{0, 0, 0} : ccColor3B{255, 255, 255});
    l->setOpacity(shadow ? 165 : 245);
    l->setVisible(false);
    addChild(l, shadow ? 11 : 13);
    map[key] = l;
    return l;
}

geode::Label* RubyOverlay::getBadgeLabel(bool shadow) {
    geode::Label*& slot = shadow ? m_badgeShadow : m_badgeLabel;
    if (slot) return slot;
    slot = geode::Label::create("", "bigFont.fnt");
    if (!slot) return nullptr;
    slot->setAnchorPoint({0.5f, 0.5f});
    slot->setColor(shadow ? ccColor3B{0, 0, 0} : ccColor3B{255, 255, 255});
    slot->setOpacity(shadow ? 165 : 250);
    slot->setVisible(false);
    addChild(slot, shadow ? 14 : 15);
    return slot;
}

void RubyOverlay::hideHudLabels() {
    for (auto& kv : m_hudLabels) kv.second->setVisible(false);
    for (auto& kv : m_hudShadows) kv.second->setVisible(false);
}

void RubyOverlay::drawHudBackground(float x, float y, float w, float h, float radius, float alpha, Palette const& p) {
    if (!m_hudDraw) return;
    float a = 255.f * alpha;
    drawRR(m_hudDraw, x - 2.f, y - 2.f, w + 4.f, h + 4.f, radius + 2.f, withAlpha(p.accent, 34.f * alpha * accentMul()));
    drawRRBorder(m_hudDraw, x, y, w, h, radius, {8, 6, 11, static_cast<GLubyte>(std::clamp(a, 0.f, 255.f))},
                 {255, 255, 255, static_cast<GLubyte>(std::clamp(a * 0.22f, 0.f, 255.f))}, 1.1f);
    if (Ruby::on("hud-accent")) {
        drawRR(m_hudDraw, x + 2.f, y + 7.f, 3.f, h - 14.f, 1.5f,
               withAlpha(p.light, std::clamp(a, 0.f, 255.f)));
    }
}

void RubyOverlay::updateHud(float dt) {
    if (!m_hudDraw) return;
    auto const& p = pal();
    float ai = accentMul();

    // FPS sampling.
    float rawDt = CCDirector::get()->getActualDeltaTime();
    if (rawDt > 0.0002f && rawDt < 0.5f) {
        float inst = 1.f / rawDt;
        m_fpsSmooth += (inst - m_fpsSmooth) * 0.12f;
    }
    m_fpsSampleTimer += dt;
    if (m_fpsSampleTimer >= 0.1f) {
        m_fpsSampleTimer = 0.f;
        m_fpsHistory.push_back(m_fpsSmooth);
        while (m_fpsHistory.size() > 90) m_fpsHistory.pop_front();
    }

    m_hudDraw->clear();
    hideHudLabels();

    // ---- Replay badge -----------------------------------------------------
    bool badgeOn = Ruby::on("replay-show-badge") && (RubyReplay::isRecording() || RubyReplay::isPlaying());
    geode::Label* badge = getBadgeLabel(false);
    geode::Label* badgeSh = getBadgeLabel(true);
    bool badgeVisible = false;
    if (badgeOn && badge && badgeSh) {
        std::string text = RubyReplay::badgeText();
        if (!text.empty()) {
            badge->setString(text.c_str());
            badgeSh->setString(text.c_str());
            auto sz = badge->getContentSize();
            float s = 11.f / std::max(1.f, sz.height);
            if (sz.width * s > m_winSize.width - 60.f) s = (m_winSize.width - 60.f) / std::max(1.f, sz.width);
            badge->setScale(s);
            badgeSh->setScale(s);
            float bw = sz.width * s + 42.f;
            float bh = 27.f;
            float bx = m_winSize.width * 0.5f - bw * 0.5f;
            float by = m_winSize.height - 18.f - bh;
            drawRRBorder(m_hudDraw, bx, by, bw, bh, 13.5f, {10, 7, 12, 214}, withAlpha(p.light, 150.f * ai + 40.f), 1.3f);
            m_hudDraw->drawDot({bx + 15.f, by + bh * 0.5f}, 3.6f, cf(withAlpha(p.light, 235.f)));
            badge->setPosition({m_winSize.width * 0.5f + 7.f, by + bh * 0.5f});
            badgeSh->setPosition({m_winSize.width * 0.5f + 8.2f, by + bh * 0.5f - 1.2f});
            badge->setColor({255, 255, 255});
            badge->setOpacity(255);
            badge->setVisible(true);
            badgeSh->setVisible(true);
            badgeVisible = true;
        }
    }
    if (!badgeVisible) {
        if (badge) badge->setVisible(false);
        if (badgeSh) badgeSh->setVisible(false);
    }

    bool hudEnabled = Ruby::on("hud-enabled");
    bool noclipInfo = Ruby::on("noclip-accuracy");
    if (!hudEnabled && !noclipInfo) return;

    auto* pl = PlayLayer::get();
    auto* lvl = pl ? pl->m_level : nullptr;

    std::vector<std::pair<std::string, std::string>> lines;
    auto add = [&lines](std::string key, std::string text) {
        lines.emplace_back(std::move(key), std::move(text));
    };
    auto fixed = [](float v, int precision) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%.*f", precision, static_cast<double>(v));
        return std::string(buf);
    };

    if (((hudEnabled && Ruby::on("hud-fps")) || ("hud-fps" == "hud-noclip-accuracy" && noclipInfo) || ("hud-fps" == "hud-noclip-deaths" && noclipInfo))) add("fps", "FPS  " + std::to_string(static_cast<int>(std::lround(m_fpsSmooth))));
    if (((hudEnabled && Ruby::on("hud-frame-time")) || ("hud-frame-time" == "hud-noclip-accuracy" && noclipInfo) || ("hud-frame-time" == "hud-noclip-deaths" && noclipInfo))) add("ms", "FRAME  " + fixed(rawDt > 0.f ? rawDt * 1000.f : 0.f, 1) + " ms");
    if (((hudEnabled && Ruby::on("hud-tps")) || ("hud-tps" == "hud-noclip-accuracy" && noclipInfo) || ("hud-tps" == "hud-noclip-deaths" && noclipInfo))) add("tps", "TPS  " + std::to_string(static_cast<int>(std::lround(RubyGame::getTpsEstimate()))));
    if (((hudEnabled && Ruby::on("hud-clock")) || ("hud-clock" == "hud-noclip-accuracy" && noclipInfo) || ("hud-clock" == "hud-noclip-deaths" && noclipInfo))) {
        std::time_t now = std::time(nullptr);
        std::tm tmv{};
#if defined(_WIN32)
        localtime_s(&tmv, &now);
#else
        localtime_r(&now, &tmv);
#endif
        char buf[32];
        if (Ruby::choice("hud-clock-format") == 0) {
            std::strftime(buf, sizeof(buf), "%H:%M:%S", &tmv);
        } else {
            std::strftime(buf, sizeof(buf), "%I:%M:%S %p", &tmv);
        }
        add("clock", std::string("TIME  ") + buf);
    }
    if (((hudEnabled && Ruby::on("hud-session-time")) || ("hud-session-time" == "hud-noclip-accuracy" && noclipInfo) || ("hud-session-time" == "hud-noclip-deaths" && noclipInfo))) {
        double secs = std::max(0.0, RubyGame::getSessionSeconds());
        int s = static_cast<int>(secs);
        char buf[32];
        if (s >= 3600) std::snprintf(buf, sizeof(buf), "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
        else std::snprintf(buf, sizeof(buf), "%02d:%02d", s / 60, s % 60);
        add("session", std::string("SESSION  ") + buf);
    }
    if (((hudEnabled && Ruby::on("hud-noclip-accuracy")) || ("hud-noclip-accuracy" == "hud-noclip-accuracy" && noclipInfo) || ("hud-noclip-accuracy" == "hud-noclip-deaths" && noclipInfo))) add("noclip_acc", "NOCLIP ACC  " + std::to_string(static_cast<int>(std::lround(RubyGame::getNoclipAccuracy()))) + "%");
    if (((hudEnabled && Ruby::on("hud-noclip-deaths")) || ("hud-noclip-deaths" == "hud-noclip-accuracy" && noclipInfo) || ("hud-noclip-deaths" == "hud-noclip-deaths" && noclipInfo))) add("noclip_deaths", "NOCLIP HITS  " + std::to_string(RubyGame::getNoclipDeaths()));
    if (((hudEnabled && Ruby::on("hud-cps")) || ("hud-cps" == "hud-noclip-accuracy" && noclipInfo) || ("hud-cps" == "hud-noclip-deaths" && noclipInfo))) add("cps", "CPS  " + std::to_string(RubyGame::getCps()));
    if (((hudEnabled && Ruby::on("hud-total-clicks")) || ("hud-total-clicks" == "hud-noclip-accuracy" && noclipInfo) || ("hud-total-clicks" == "hud-noclip-deaths" && noclipInfo))) add("clicks", "CLICKS  " + std::to_string(RubyGame::getTotalClicks()));
    if (((hudEnabled && Ruby::on("hud-replay-status")) || ("hud-replay-status" == "hud-noclip-accuracy" && noclipInfo) || ("hud-replay-status" == "hud-noclip-deaths" && noclipInfo))) add("replay_status", "REPLAY  " + RubyReplay::statusText());
    if (((hudEnabled && Ruby::on("hud-replay-tick")) || ("hud-replay-tick" == "hud-noclip-accuracy" && noclipInfo) || ("hud-replay-tick" == "hud-noclip-deaths" && noclipInfo))) add("replay_tick", "TICK  " + std::to_string(RubyReplay::currentTick()));
    if (((hudEnabled && Ruby::on("hud-speed")) || ("hud-speed" == "hud-noclip-accuracy" && noclipInfo) || ("hud-speed" == "hud-noclip-deaths" && noclipInfo))) add("speed", "SPEED  " + fixed(RubyGame::getSpeedMultiplier(), 2) + "x");
    if (((hudEnabled && Ruby::on("hud-noclip-state")) || ("hud-noclip-state" == "hud-noclip-accuracy" && noclipInfo) || ("hud-noclip-state" == "hud-noclip-deaths" && noclipInfo))) {
        std::string state = RubyGame::isNoclipActive() ? "NOCLIP  ACTIVE" : "NOCLIP  OFF";
        add("noclip_state", state);
    }

    if (pl && lvl) {
        if (((hudEnabled && Ruby::on("hud-level-name")) || ("hud-level-name" == "hud-noclip-accuracy" && noclipInfo) || ("hud-level-name" == "hud-noclip-deaths" && noclipInfo))) add("level_name", "LEVEL  " + shorten(lvl->m_levelName, 34));
        if (((hudEnabled && Ruby::on("hud-attempts")) || ("hud-attempts" == "hud-noclip-accuracy" && noclipInfo) || ("hud-attempts" == "hud-noclip-deaths" && noclipInfo))) add("attempts", "ATTEMPT  " + std::to_string(pl->m_attempts));
        if (((hudEnabled && Ruby::on("hud-progress")) || ("hud-progress" == "hud-noclip-accuracy" && noclipInfo) || ("hud-progress" == "hud-noclip-deaths" && noclipInfo))) {
            int pct = std::clamp(static_cast<int>(std::lround(pl->getCurrentPercent())), 0, 100);
            add("progress", "PROGRESS  " + std::to_string(pct) + "%");
        }
        if (((hudEnabled && Ruby::on("hud-best")) || ("hud-best" == "hud-noclip-accuracy" && noclipInfo) || ("hud-best" == "hud-noclip-deaths" && noclipInfo))) add("best", "BEST  " + std::to_string(static_cast<int>(lvl->m_normalPercent)) + "%");
        if (((hudEnabled && Ruby::on("hud-practice")) || ("hud-practice" == "hud-noclip-accuracy" && noclipInfo) || ("hud-practice" == "hud-noclip-deaths" && noclipInfo))) add("practice", std::string("MODE  ") + (pl->m_isPracticeMode ? "PRACTICE" : "NORMAL"));
        if (((hudEnabled && Ruby::on("hud-checkpoints")) || ("hud-checkpoints" == "hud-noclip-accuracy" && noclipInfo) || ("hud-checkpoints" == "hud-noclip-deaths" && noclipInfo))) {
            int count = pl->m_checkpointArray ? static_cast<int>(pl->m_checkpointArray->count()) : 0;
            add("checkpoints", "CHECKPOINTS  " + std::to_string(count));
        }
        if (((hudEnabled && Ruby::on("hud-position")) || ("hud-position" == "hud-noclip-accuracy" && noclipInfo) || ("hud-position" == "hud-noclip-deaths" && noclipInfo)) && pl->m_player1) {
            auto pos = pl->m_player1->getPosition();
            add("position", "POS  " + std::to_string(static_cast<int>(pos.x)) + ", " + std::to_string(static_cast<int>(pos.y)));
        }
        if (((hudEnabled && Ruby::on("hud-velocity")) || ("hud-velocity" == "hud-noclip-accuracy" && noclipInfo) || ("hud-velocity" == "hud-noclip-deaths" && noclipInfo)) && pl->m_player1) {
            add("velocity", "VEL Y  " + fixed(static_cast<float>(pl->m_player1->m_yVelocity), 1));
        }
        if (((hudEnabled && Ruby::on("hud-level-id")) || ("hud-level-id" == "hud-noclip-accuracy" && noclipInfo) || ("hud-level-id" == "hud-noclip-deaths" && noclipInfo))) add("level_id", "ID  " + std::to_string(static_cast<int>(lvl->m_levelID)));
        if (((hudEnabled && Ruby::on("hud-level-creator")) || ("hud-level-creator" == "hud-noclip-accuracy" && noclipInfo) || ("hud-level-creator" == "hud-noclip-deaths" && noclipInfo))) add("level_creator", "CREATOR  " + shorten(lvl->m_creatorName, 28));
        if (((hudEnabled && Ruby::on("hud-level-difficulty")) || ("hud-level-difficulty" == "hud-noclip-accuracy" && noclipInfo) || ("hud-level-difficulty" == "hud-noclip-deaths" && noclipInfo))) add("level_diff", "DIFFICULTY  " + std::to_string(static_cast<int>(lvl->m_difficulty)));
        if (((hudEnabled && Ruby::on("hud-level-length")) || ("hud-level-length" == "hud-noclip-accuracy" && noclipInfo) || ("hud-level-length" == "hud-noclip-deaths" && noclipInfo))) add("level_len", "LENGTH  " + std::to_string(lvl->m_levelLength));
        if (((hudEnabled && Ruby::on("hud-level-stars")) || ("hud-level-stars" == "hud-noclip-accuracy" && noclipInfo) || ("hud-level-stars" == "hud-noclip-deaths" && noclipInfo))) add("level_stars", "STARS  " + std::to_string(static_cast<int>(lvl->m_stars)));
        if (((hudEnabled && Ruby::on("hud-level-coins")) || ("hud-level-coins" == "hud-noclip-accuracy" && noclipInfo) || ("hud-level-coins" == "hud-noclip-deaths" && noclipInfo))) add("level_coins", "COINS  " + std::to_string(lvl->m_coins));
        if (((hudEnabled && Ruby::on("hud-song-id")) || ("hud-song-id" == "hud-noclip-accuracy" && noclipInfo) || ("hud-song-id" == "hud-noclip-deaths" && noclipInfo))) add("song_id", "SONG  " + std::to_string(lvl->m_songID));
        if (((hudEnabled && Ruby::on("hud-object-count")) || ("hud-object-count" == "hud-noclip-accuracy" && noclipInfo) || ("hud-object-count" == "hud-noclip-deaths" && noclipInfo))) add("object_count", "OBJECTS  " + std::to_string(static_cast<int>(lvl->m_objectCount)));
    }

    if (lines.empty() && !(hudEnabled && Ruby::on("hud-fps-graph"))) return;

    static constexpr float sizeVals[] = {0.42f, 0.50f, 0.58f};
    float baseScale = sizeVals[std::clamp(Ruby::choice("hud-size"), 0, 2)];
    bool shadowOn = Ruby::on("hud-shadow");
    bool bgOn = Ruby::on("hud-bg");
    bool inlineMode = Ruby::on("hud-inline");
    bool graphOn = hudEnabled && Ruby::on("hud-fps-graph");
    static constexpr float opacityVals[] = {0.50f, 0.70f, 0.85f, 1.0f};
    float hudAlpha = opacityVals[std::clamp(Ruby::choice("hud-opacity"), 0, 3)];
    int cornerIdx = std::clamp(Ruby::choice("hud-corner"), 0, 5);
    float margin = 12.f;
    if (badgeVisible) margin += 24.f;

    if (inlineMode) {
        std::string joined;
        for (size_t i = 0; i < lines.size(); ++i) {
            if (i > 0) joined += "   |   ";
            joined += lines[i].second;
        }
        geode::Label* l = getHudLabel("inline", false);
        geode::Label* sh = shadowOn ? getHudLabel("inline", true) : nullptr;
        if (l && !joined.empty()) {
            l->setString(joined.c_str());
            auto sz = l->getContentSize();
            float s = baseScale;
            float maxTextW = std::max(80.f, m_winSize.width - 48.f);
            if (sz.width * s > maxTextW) s = maxTextW / std::max(1.f, sz.width);
            float textW = sz.width * s;
            float lineH = sz.height * s;
            float padX = 14.f;
            float blockW = textW + (Ruby::on("hud-accent") ? 12.f : 0.f) + padX * 2.f;
            float blockH = lineH + 16.f;
            float bx = margin;
            if (cornerIdx == 1 || cornerIdx == 4) bx = (m_winSize.width - blockW) * 0.5f;
            else if (cornerIdx == 2 || cornerIdx == 5) bx = m_winSize.width - margin - blockW;
            float by = margin;
            if (cornerIdx <= 2) by = m_winSize.height - margin - blockH;
            float textX = bx + padX + (Ruby::on("hud-accent") ? 4.f : 0.f);
            float textY = by + blockH * 0.5f;
            if (bgOn) drawHudBackground(bx, by, blockW, blockH, 10.f, hudAlpha * 0.62f, p);
            l->setScale(s);
            l->setPosition({textX, textY});
            l->setColor({255, 255, 255});
            l->setOpacity(static_cast<GLubyte>(std::clamp(hudAlpha * 245.f, 0.f, 255.f)));
            l->setVisible(true);
            if (sh) {
                sh->setString(joined.c_str());
                sh->setScale(s);
                sh->setPosition({textX + 1.2f, textY - 1.2f});
                sh->setVisible(true);
            }
        }
        return;
    }

    // Stacked lines: measure first.
    float lineGap = 4.f;
    float maxLineW = 0.f;
    float totalTextH = 0.f;
    struct LineMetrics {
        std::string key;
        std::string text;
        float w;
        float h;
    };
    std::vector<LineMetrics> metrics;
    metrics.reserve(lines.size());
    for (auto const& kv : lines) {
        geode::Label* l = getHudLabel(kv.first, false);
        if (!l) continue;
        l->setString(kv.second.c_str());
        auto sz = l->getContentSize();
        float w = sz.width * baseScale;
        float h = sz.height * baseScale;
        maxLineW = std::max(maxLineW, w);
        totalTextH += h + lineGap;
        metrics.push_back({kv.first, kv.second, w, h});
    }
    if (!metrics.empty()) totalTextH -= lineGap;

    float graphW = graphOn ? 104.f : 0.f;
    float graphH = graphOn ? 34.f : 0.f;
    float contentW = std::max(maxLineW, graphW);
    float padX = 14.f;
    float blockW = contentW + (Ruby::on("hud-accent") ? 12.f : 0.f) + padX * 2.f;
    float blockH = totalTextH + (graphOn ? graphH + 6.f : 0.f) + 16.f;
    if (metrics.empty()) {
        blockW = graphW + padX * 2.f;
        blockH = graphH + 16.f;
    }
    blockW = std::min(blockW, m_winSize.width - 16.f);

    float bx = margin;
    if (cornerIdx == 1 || cornerIdx == 4) bx = (m_winSize.width - blockW) * 0.5f;
    else if (cornerIdx == 2 || cornerIdx == 5) bx = m_winSize.width - margin - blockW;
    float by = margin;
    if (cornerIdx <= 2) by = m_winSize.height - margin - blockH;
    float textX = bx + padX + (Ruby::on("hud-accent") ? 4.f : 0.f);

    if (bgOn) {
        drawHudBackground(bx, by, blockW, blockH, 10.f, hudAlpha * 0.62f, p);
    }

    float cursorY = by + blockH - 8.f;
    geode::Label* lastLabel = nullptr;
    for (auto const& lm : metrics) {
        geode::Label* l = getHudLabel(lm.key, false);
        if (!l) continue;
        float centerY = cursorY - lm.h * 0.5f;
        l->setScale(baseScale);
        l->setPosition({textX, centerY});
        l->setColor({255, 255, 255});
        l->setOpacity(static_cast<GLubyte>(std::clamp(hudAlpha * 245.f, 0.f, 255.f)));
        l->setVisible(true);
        if (shadowOn) {
            geode::Label* sh = getHudLabel(lm.key, true);
            if (sh) {
                sh->setString(lm.text.c_str());
                sh->setScale(baseScale);
                sh->setPosition({textX + 1.2f, centerY - 1.2f});
                sh->setVisible(true);
            }
        }
        cursorY -= lm.h + lineGap;
        lastLabel = l;
    }
    (void)lastLabel;

    if (graphOn) {
        float gx = textX;
        float gy = by + 8.f;
        float gw = contentW;
        float gh = graphH;
        drawRR(m_hudDraw, gx - 2.f, gy - 2.f, gw + 4.f, gh + 4.f, 5.f, {0, 0, 0, 96});
        m_hudDraw->drawRect({gx, gy}, {gx + gw, gy + 1.f}, cf({255, 255, 255, 22}), 0.f, cf({255, 255, 255, 22}));
        if (m_fpsHistory.size() >= 2) {
            float maxFps = 75.f;
            for (float f : m_fpsHistory) maxFps = std::max(maxFps, f);
            maxFps = std::max(maxFps, 30.f);
            CCPoint prev{};
            bool first = true;
            size_t n = m_fpsHistory.size();
            for (size_t i = 0; i < n; ++i) {
                float t = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, n - 1));
                float v = std::clamp(m_fpsHistory[i] / maxFps, 0.f, 1.f);
                CCPoint pt{gx + t * gw, gy + 3.f + v * (gh - 6.f)};
                if (!first) {
                    m_hudDraw->drawSegment(prev, pt, 1.35f, cf(withAlpha(p.light, 235.f)));
                }
                prev = pt;
                first = false;
            }
            m_hudDraw->drawDot(prev, 2.4f, cf(withAlpha(p.light, 255.f)));
        }
        geode::Label* gLabel = getHudLabel("graph_title", false);
        if (gLabel) {
            gLabel->setString(("FPS " + std::to_string(static_cast<int>(std::lround(m_fpsSmooth)))).c_str());
            auto sz = gLabel->getContentSize();
            float gs = 8.5f / std::max(1.f, sz.height);
            gLabel->setScale(gs);
            gLabel->setPosition({gx + 3.f, gy + gh - 7.f});
            gLabel->setColor({255, 255, 255});
            gLabel->setOpacity(static_cast<GLubyte>(std::clamp(hudAlpha * 190.f, 0.f, 255.f)));
            gLabel->setVisible(true);
        }
    }
    (void)ai;
}

// ---------------------------------------------------------------------------
// Touch input
// ---------------------------------------------------------------------------

void RubyOverlay::cancelPress() {
    m_press = Press::None;
    m_pressedIndex = -1;
    m_pressedCat = -1;
    m_dragScroll = false;
    m_dragScrollbar = false;
}

bool RubyOverlay::ccTouchBegan(CCTouch* touch, CCEvent* event) {
    (void)event;
    if (!touch) return false;
    CCPoint world = touch->getLocation();

    if (m_state == State::Closed) {
        if (!iconAllowed() || !m_iconSprite || !m_iconSprite->isVisible()) return false;
        m_iconSize = iconSizeSetting();
        float hitR = std::max(34.f, m_iconSize * 0.62f);
        float dx = world.x - m_iconVisualPos.x;
        float dy = world.y - m_iconVisualPos.y;
        if (dx * dx + dy * dy > hitR * hitR) return false;
        m_iconTouchActive = true;
        m_iconDragging = false;
        m_iconTouchStart = world;
        m_iconStartPos = m_iconVisualPos;
        m_iconDragPos = m_iconVisualPos;
        if (Ruby::on("ui-icon-pulse")) m_iconPressAnim = 0.86f;
        return true;
    }
    if (m_state != State::Open) return false;

    CCPoint local = m_panel->convertToNodeSpace(world);

    // Let the search field receive touches inside its rectangle.
    if (m_searchInput && m_searchInput->isVisible() && Ruby::on("ui-search-bar") && inSearch(local) &&
        local.x >= 0.f && local.x <= PW && local.y >= 0.f && local.y <= PH) {
        return false;
    }
    if (m_searchInput && m_searchInput->isFocused()) {
        m_searchInput->unfocus();
    }

    cancelPress();
    m_touchStartLocal = local;

    // Outside the panel.
    if (local.x < 0.f || local.x > PW || local.y < 0.f || local.y > PH) {
        m_press = Press::Backdrop;
        return true;
    }

    if (inClose(local)) {
        m_press = Press::Close;
        return true;
    }
    if (inChip(local)) {
        m_press = Press::Chip;
        return true;
    }
    int cat = hitCategory(local);
    if (cat >= 0) {
        m_press = Press::Category;
        m_pressedCat = cat;
        rebuildAll();
        return true;
    }
    if (inScrollbar(local)) {
        m_press = Press::Scrollbar;
        m_dragScrollbar = true;
        scrollToRow(scrollbarRow(local));
        return true;
    }
    if (local.x >= CONTENT_X - 8.f && local.x <= PW - 24.f && local.y >= VIEW_BOTTOM && local.y <= VIEW_TOP) {
        m_press = Press::Card;
        m_startRow = m_scrollRow;
        m_pressedIndex = cardIndexAt(local);
        m_dragScroll = false;
        if (m_pressedIndex >= 0) rebuildAll();
        return true;
    }
    if (local.x >= CONTENT_X - 8.f && local.x <= PW - 24.f && local.y < VIEW_BOTTOM) {
        m_press = Press::PanelEmpty;
        return true;
    }
    m_press = Press::PanelEmpty;
    return true;
}

void RubyOverlay::ccTouchMoved(CCTouch* touch, CCEvent* event) {
    (void)event;
    if (!touch) return;
    CCPoint world = touch->getLocation();

    if (m_iconTouchActive) {
        CCPoint delta{world.x - m_iconTouchStart.x, world.y - m_iconTouchStart.y};
        if (!m_iconDragging && delta.getLength() > 10.f) {
            m_iconDragging = true;
        }
        if (m_iconDragging && !Ruby::on("ui-lock-icon")) {
            m_iconDragPos = clampIconPos({m_iconStartPos.x + delta.x, m_iconStartPos.y + delta.y});
        }
        return;
    }

    if (m_state != State::Open) return;
    CCPoint local = m_panel->convertToNodeSpace(world);

    if (m_press == Press::Scrollbar || m_dragScrollbar) {
        m_dragScrollbar = true;
        scrollToRow(scrollbarRow(local));
        return;
    }

    if (m_press == Press::Card) {
        float dy = local.y - m_touchStartLocal.y;
        if (!m_dragScroll && std::abs(dy) > 10.f) {
            m_dragScroll = true;
            m_pressedIndex = -1;
            rebuildAll();
        }
        if (m_dragScroll) {
            float pitch = getCardHeight() + getRowGap();
            int newRow = m_startRow - static_cast<int>(std::llround(dy / std::max(1.f, pitch)));
            scrollToRow(newRow);
        }
    }
}

void RubyOverlay::handleIconTouchEnded() {
    bool wasDragging = m_iconDragging;
    m_iconTouchActive = false;
    m_iconDragging = false;

    if (wasDragging && !Ruby::on("ui-lock-icon")) {
        CCPoint p = clampIconPos(m_iconDragPos);
        if (Ruby::on("ui-snap-icon")) {
            float snapX = std::max(34.f, m_winSize.width * 0.11f);
            float snapY = std::max(34.f, m_winSize.height * 0.12f);
            float pad = std::max(12.f, m_iconSize * 0.62f);
            if (p.x < snapX) p.x = pad;
            else if (p.x > m_winSize.width - snapX) p.x = std::min(m_winSize.width - 12.f, m_winSize.width - pad);
            if (p.y < snapY) p.y = pad;
            else if (p.y > m_winSize.height - snapY) p.y = std::min(m_winSize.height - 12.f, m_winSize.height - pad);
        }
        m_iconDragPos = clampIconPos(p);
        if (m_winSize.width > 0.f && m_winSize.height > 0.f) {
            m_iconNX = std::clamp(m_iconDragPos.x / m_winSize.width, 0.f, 1.f);
            m_iconNY = std::clamp(m_iconDragPos.y / m_winSize.height, 0.f, 1.f);
        }
        m_iconCustom = true;
        m_iconVisualPos = m_iconDragPos;
        saveIconPos();
    } else {
        // Tap: open the menu from the ruby icon.
        m_iconVisualPos = clampIconPos(m_iconVisualPos);
        openMenu();
    }
}

void RubyOverlay::ccTouchEnded(CCTouch* touch, CCEvent* event) {
    (void)event;
    if (!touch) {
        cancelPress();
        m_iconTouchActive = false;
        m_iconDragging = false;
        return;
    }
    CCPoint world = touch->getLocation();

    if (m_iconTouchActive) {
        handleIconTouchEnded();
        return;
    }

    if (m_state != State::Open) {
        cancelPress();
        return;
    }

    CCPoint local = m_panel->convertToNodeSpace(world);
    Press press = m_press;
    int cat = m_pressedCat;
    int idx = m_pressedIndex;
    bool dragged = m_dragScroll;
    cancelPress();

    if (press == Press::Close) {
        if (inClose(local)) {
            closeMenu();
            return;
        }
    } else if (press == Press::Chip) {
        if (inChip(local)) {
            m_onlyEnabled = !m_onlyEnabled;
            m_scrollRow = 0;
            m_pressedIndex = -1;
            rebuildAll();
            return;
        }
    } else if (press == Press::Category) {
        if (cat >= 0 && hitCategory(local) == cat) {
            selectCategory(cat);
            return;
        }
    } else if (press == Press::Card) {
        if (!dragged && idx >= 0 && idx < static_cast<int>(m_filtered.size()) && cardIndexAt(local) == idx) {
            FeatureDef const* f = m_filtered[static_cast<size_t>(idx)];
            if (f) {
                activateFeature(f);
                if (m_state == State::Closed || m_state == State::Closing) return;
            }
        }
    } else if (press == Press::Backdrop) {
        if (Ruby::on("ui-backdrop-close")) {
            closeMenu();
            return;
        }
    }

    if (m_state == State::Open) {
        rebuildAll();
    }
}

void RubyOverlay::ccTouchCancelled(CCTouch* touch, CCEvent* event) {
    (void)touch;
    (void)event;
    cancelPress();
    if (m_iconTouchActive) {
        m_iconTouchActive = false;
        m_iconDragging = false;
        m_iconPressAnim = 1.f;
    }
}

bool RubyOverlay::scrollWheel(float y, float x) {
    (void)x;
    if (m_state != State::Open) return false;
    if (y == 0.f) return false;
    int delta = y > 0.f ? -1 : 1;
    scrollToRow(m_scrollRow + delta);
    return true;
}

// ---------------------------------------------------------------------------
// Overlay integration
// ---------------------------------------------------------------------------

namespace RubyUI {

namespace {
RubyOverlay* g_overlay = nullptr;
}

void install() {
    Ruby::setChangeCallback([]() {
        RubyGame::onConfigChanged();
        if (g_overlay && g_overlay->getParent()) {
            g_overlay->refreshFromConfig();
        }
    });
}

void attachOverlay() {
    if (g_overlay && g_overlay->getParent()) return;
    auto* manager = OverlayManager::get();
    if (!manager) return;
    g_overlay = RubyOverlay::create();
    if (g_overlay) {
        manager->addChild(g_overlay, 1000);
    }
}

void detachOverlay() {
    g_overlay = nullptr;
}

void toggleMenu() {
    if (!g_overlay || !g_overlay->getParent()) {
        attachOverlay();
    }
    if (g_overlay && g_overlay->getParent()) {
        g_overlay->toggleMenu();
    }
}

bool isMenuOpen() {
    return g_overlay && g_overlay->getParent() && g_overlay->menuOpen();
}

} // namespace RubyUI
