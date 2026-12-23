#pragma once

#include <Geode/Geode.hpp>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Ruby {

enum class FType : uint8_t {
    Toggle,
    Choice,
    Action,
};

struct FeatureDef {
    std::string key;
    std::string name;
    std::string desc;
    FType type = FType::Toggle;
    std::vector<std::string> options;
    int defaultIndex = 0;
    bool dangerous = false;
};

struct CategoryDef {
    std::string key;
    std::string name;
    std::string desc;
    std::vector<FeatureDef> items;
};

std::vector<CategoryDef> const& categories();
size_t featureCount();
FeatureDef const* findFeature(std::string_view key);

bool on(std::string_view key);
int choice(std::string_view key);
void setOn(std::string_view key, bool value);
void setChoice(std::string_view key, int value);

void init();
void setChangeCallback(std::function<void()> cb);

void captureOriginalIcons();
void applyIconSettings();
void restoreOriginalIcons(bool force = false);
void applyFpsTarget();
bool isIconHackActive();

} // namespace Ruby
