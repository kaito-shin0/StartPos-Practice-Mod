#include "AutoSwitchPopup.hpp"
#include "../AutoSwitch.hpp"
#include "../Mod.hpp"
#include "../Tracker.hpp"
#include <Geode/ui/TextInput.hpp>

using namespace geode::prelude;

namespace sp {
namespace {
    constexpr float W = 420.f, H = 290.f;
    CCLabelBMFont* label(CCNode* parent, std::string const& text, float scale, CCPoint pos, float width) {
        auto* node = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        node->setScale(std::min(scale, width / std::max(1.f, node->getContentSize().width)));
        node->setPosition(pos);
        parent->addChild(node);
        return node;
    }
    CCMenuItemSpriteExtra* button(char const* title, CCObject* target, SEL_MenuHandler callback) {
        auto* sprite = ButtonSprite::create(title, "goldFont.fnt", "GJ_button_02.png", 0.6f);
        auto size = sprite->getContentSize();
        sprite->setScale(std::min({1.f, 102.f / size.width, 28.f / size.height}));
        return CCMenuItemSpriteExtra::create(sprite, target, callback);
    }
}

AutoSwitchPopup* AutoSwitchPopup::create() {
    auto* ret = new AutoSwitchPopup();
    if (ret->init()) { ret->autorelease(); return ret; }
    delete ret;
    return nullptr;
}
void AutoSwitchPopup::open() { if (auto* popup = create()) popup->show(); }

bool AutoSwitchPopup::init() {
    if (!Popup::init(W, H, "GJ_square05.png")) return false;
    setTitle("Linked original profile");
    auto win = CCDirector::get()->getWinSize();
    m_mainLayer->setScale(std::min({1.f, (win.width - 24.f) / W, (win.height - 12.f) / H}));
    m_content = CCNode::create();
    m_mainLayer->addChild(m_content, 5);
    rebuild();
    return true;
}
void AutoSwitchPopup::addItem(CCNode* item, CCPoint const& position) {
    item->setPosition(position); m_buttonMenu->addChild(item); m_items.push_back(item);
}
void AutoSwitchPopup::queueRebuild() {
    Loader::get()->queueInMainThread([self = Ref<AutoSwitchPopup>(this)] {
        if (self->getParent()) self->rebuild();
    });
}
void AutoSwitchPopup::rebuild() {
    m_content->removeAllChildren();
    for (auto* item : m_items) item->removeFromParent();
    m_items.clear(); m_idInput = nullptr; m_status = nullptr; m_target = nullptr;
    auto* p = autoswitch::activeProfile();
    if (!p) {
        label(m_content, "Open your StartPos copy and save its Profile first.", 0.4f, {W / 2, H / 2}, W - 40);
        return;
    }
    const bool original = autoswitch::inOriginal();
    const auto& points = p->checkpoints;
    const int run = original ? Tracker::get().runNumber() : p->nextRun;
    label(m_content, p->name, 0.42f, {W / 2, H - 44}, W - 40)->setColor({160,235,255});
    const auto info = points.empty() ? "No checkpoints saved yet"
        : fmt::format("{} saved targets | Session {}: 0% -> SP{}", points.size(), run, run);
    label(m_content, info, 0.36f, {W / 2, H - 64}, W - 40)->setColor({255,226,122});
    label(m_content, original ? "ORIGINAL: read-only tracking / Jump locked"
                              : "Save the original ID and clone checkpoint map below", 0.32f,
          {W / 2, H - 84}, W - 40);

    label(m_content, "Original level ID", 0.4f, {W / 2, 181}, W - 40);
    if (!original) {
        m_idInput = TextInput::create(210.f, "Rated Demon ID", "bigFont.fnt");
        m_idInput->setFilter("0123456789");
        m_idInput->setMaxCharCount(10);
        m_idInput->setString(p->originalLevelID > 0 ? std::to_string(p->originalLevelID) : "");
        m_idInput->setPosition({155.f, 153.f});
        m_content->addChild(m_idInput);
        addItem(button("Save link", this, menu_selector(AutoSwitchPopup::onSaveId)), {337.f, 153.f});
    } else {
        label(m_content, std::to_string(p->originalLevelID) + " (edit this link in the clone)", 0.42f,
              {W / 2, 153.f}, W - 40)->setColor({150,255,160});
    }
    auto* toggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(AutoSwitchPopup::onToggle), 0.55f);
    toggle->toggle(p->enabled);
    addItem(toggle, {55.f, 114.f});
    label(m_content, p->enabled ? "Profile enabled" : "Profile disabled", 0.37f, {175.f, 114.f}, 190);

    if (!original) {
        addItem(button("Target -1", this, menu_selector(AutoSwitchPopup::onRunDown)), {80.f, 77.f});
        addItem(button("Target +1", this, menu_selector(AutoSwitchPopup::onRunUp)), {210.f, 77.f});
        addItem(button("Open original", this, menu_selector(AutoSwitchPopup::onSwitchNow)), {340.f, 77.f});
    } else {
        label(m_content, "Choose any 0%-to-target session in the practice menu.", 0.34f, {W/2, 77.f}, W-40);
    }
    m_status = label(m_content, "Goals are imported estimates; no StartPos is added to the original.",
                     0.28f, {W / 2, 47.f}, W - 30);
    label(m_content, "Guard reduces risk, not a ban guarantee. Disable other cheats.", 0.28f,
          {W / 2, 27.f}, W - 30)->setColor({255,210,130});
}

void AutoSwitchPopup::setStatus(std::string const& text, ccColor3B color) {
    if (!m_status) return;
    m_status->setString(text.c_str());
    m_status->limitLabelWidth(W-30, 0.3f, 0.15f);
    m_status->setColor(color);
}
void AutoSwitchPopup::onToggle(CCObject*) {
    if (auto* p = autoswitch::activeProfile()) {
        p->enabled = !p->enabled;
        if (autoswitch::inOriginal()) setSessionChoice(p->enabled ? SessionChoice::Enabled : SessionChoice::Skipped);
        autoswitch::ProfileStore::get().save();
        queueRebuild();
    }
}
void AutoSwitchPopup::onSaveId(CCObject*) {
    if (!m_idInput || autoswitch::inOriginal()) return;
    const auto error = autoswitch::levelIDError(m_idInput->getString());
    if (!error.empty()) { setStatus(error, {255,130,130}); return; }
    const int id = static_cast<int>(*autoswitch::parseLevelID(m_idInput->getString()));
    if (!autoswitch::saveOriginalID(id)) {
        setStatus("Use the original's ID, not this clone's ID.", {255,130,130});
        return;
    }
    Notification::create("Original link and checkpoint map saved.", NotificationIcon::Success)->show();
    queueRebuild();
}
void AutoSwitchPopup::onRunDown(CCObject*) {
    auto* p = autoswitch::activeProfile();
    if (!p || autoswitch::inOriginal()) return;
    p->nextRun = std::max(1, p->nextRun - 1);
    autoswitch::ProfileStore::get().save(); queueRebuild();
}
void AutoSwitchPopup::onRunUp(CCObject*) {
    auto* p = autoswitch::activeProfile();
    if (!p || autoswitch::inOriginal()) return;
    p->nextRun = std::min(std::max(1, static_cast<int>(p->checkpoints.size())), p->nextRun + 1);
    autoswitch::ProfileStore::get().save(); queueRebuild();
}
void AutoSwitchPopup::onResetRun(CCObject*) {
    auto* p = autoswitch::activeProfile();
    if (!p || autoswitch::inOriginal()) return;
    p->nextRun = 1; autoswitch::ProfileStore::get().save(); queueRebuild();
}
void AutoSwitchPopup::onSwitchNow(CCObject*) {
    if (auto* p = autoswitch::activeProfile(); p && !autoswitch::inOriginal())
        autoswitch::requestSwitchToOriginal(p->originalLevelID, true);
}
}
