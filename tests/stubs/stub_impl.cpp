#include <Geode/Geode.hpp>
cocos2d::CCDirector* cocos2d::CCDirector::get() { static CCDirector d; return &d; }
