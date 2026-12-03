#pragma once

#include <Geode/ui/Popup.hpp>

#include <vector>

namespace sp {
    /// The StartPos Practice+ menu, opened from the pause screen.
    ///
    /// The header shows the active Run and session. The list shows the sessions
    /// of the active Run ("0% -> SP1", "SP1 -> SP2", ...), each with its deaths,
    /// time, best fluke, a done checkbox and a Jump button. The footer switches
    /// Run and sends the Discord recap.
    class PracticePopup : public geode::Popup {
    public:
        static PracticePopup* create();
        /// Opens the menu. (Named open() because FLAlertLayer::show() is virtual.)
        static void open();

    protected:
        bool init() override;

        /// Rebuilds everything from the current Tracker state.
        void rebuild();
        /// Rebuilds on the next frame (safe inside button callbacks).
        void queueRebuild();
        void addItem(cocos2d::CCNode* item, cocos2d::CCPoint const& position);

        void onToggle(cocos2d::CCObject* sender);
        void onJump(cocos2d::CCObject* sender);
        void onTrack(cocos2d::CCObject* sender);
        void onPrevRun(cocos2d::CCObject* sender);
        void onNextRun(cocos2d::CCObject* sender);
        void onPrevPage(cocos2d::CCObject* sender);
        void onNextPage(cocos2d::CCObject* sender);
        void onRecap(cocos2d::CCObject* sender);
        void onReset(cocos2d::CCObject* sender);
        void onClose(cocos2d::CCObject* sender) override;

        cocos2d::CCNode* m_content = nullptr;       ///< labels + row backgrounds
        std::vector<cocos2d::CCNode*> m_items;      ///< buttons inside m_buttonMenu
        int m_page = 0;
    };
}
