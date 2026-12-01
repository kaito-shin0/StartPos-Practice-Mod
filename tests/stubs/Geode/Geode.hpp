// Host-only stand-ins for the small part of Geode/cocos2d that
// src/VisualRepair.cpp touches, so our own code can be compiled and typed
// against it without the real SDK. NOT the SDK: never used in the mod build.
#pragma once

#include <cmath>
#include <string>
#include <vector>

namespace fmt {
    template <class... A>
    inline std::string format(std::string f, A&&...) { return f; }
}

namespace cocos2d {
    class CCNode {
    public:
        virtual ~CCNode() = default;
        float getScale() { return m_fScale; }
        void setScale(float s) { m_fScale = s; }
        void resumeSchedulerAndActions() { m_running = true; }
        bool isRunning() { return m_running; }
    private:
        float m_fScale = 1.f;
        bool m_running = true;
    };

    class CCSprite : public CCNode {};
    class CCScene : public CCNode {};
    class CCLabelBMFont : public CCNode {};

    class CCDirector {
    public:
        static CCDirector* get();
        CCScene* getRunningScene() { return m_scene; }
        CCScene* m_scene = nullptr;
    };
}

class GameObject : public cocos2d::CCSprite {
public:
    int   m_objectID    = 0;
    float m_startScaleX = 1.f;
};

class HardStreak : public cocos2d::CCNode {
public:
    float m_waveSize = 20.f;
};

class PlayerObject : public cocos2d::CCNode {
public:
    HardStreak* m_waveTrail = nullptr;
    bool             m_isDead    = false;
};

class PlayLayer : public cocos2d::CCNode {
public:
    cocos2d::CCNode*          m_objectLayer = nullptr;
    PlayerObject*             m_player1     = nullptr;
    PlayerObject*             m_player2     = nullptr;
    bool                      m_isPaused    = false;
    std::vector<GameObject*>* m_objects     = nullptr;
};

namespace geode::prelude {
    using namespace cocos2d;
    using ::GameObject;
    using ::PlayLayer;
    using ::PlayerObject;

    template <class T>
    struct CCArrayExt {
        // Mirrors the real Geode helper: constructed from a CCArray-like pointer.
        std::vector<T> items;
        explicit CCArrayExt(std::vector<T>* source) {
            if (source) items = *source;
        }
        auto begin() { return items.begin(); }
        auto end() { return items.end(); }
    };

    namespace log {
        template <class... A>
        inline void info(std::string const&, A&&...) {}
        template <class... A>
        inline void warn(std::string const&, A&&...) {}
    }
}
