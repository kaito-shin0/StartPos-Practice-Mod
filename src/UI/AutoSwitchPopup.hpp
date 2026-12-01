#pragma once

#include <Geode/ui/Popup.hpp>
#include <vector>

namespace sp {
    /// Clean profile editor for the clone -> original level auto-switch feature.
    class AutoSwitchPopup : public geode::Popup {
    public:
        static AutoSwitchPopup* create();
        static void open();

    protected:
        bool init() override;
        void rebuild();
        void queueRebuild();
        void addItem(cocos2d::CCNode* item, cocos2d::CCPoint const& position);
        void setStatus(std::string const& message, cocos2d::ccColor3B color);

        void onToggle(cocos2d::CCObject* sender);
        void onSaveId(cocos2d::CCObject* sender);
        void onRunDown(cocos2d::CCObject* sender);
        void onRunUp(cocos2d::CCObject* sender);
        void onResetRun(cocos2d::CCObject* sender);
        void onSwitchNow(cocos2d::CCObject* sender);

        cocos2d::CCNode* m_content = nullptr;
        std::vector<cocos2d::CCNode*> m_items;
        geode::TextInput* m_idInput = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        cocos2d::CCLabelBMFont* m_target = nullptr;
    };
}
