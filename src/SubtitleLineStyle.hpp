#pragma once
#include <array>
#include <string>
#include <cstdint>
namespace GakuStage {
struct SubtitleLineStyle {
    float x = 50, y = 10, width = 84, size = 25, outlineWidth = 0.18f;
    float characterSpacing = 0, lineSpacing = 0;
    std::array<float, 4> color{1, 1, 1, 1};
    std::array<uint8_t, 4> outline{0, 0, 0, 255};
    int alignment = 514, fontStyle = 0;
    std::string font;
    bool topAligned = false;
    bool shadowEnabled = true;
    std::array<float, 4> shadowColor{33 / 255.f, 33 / 255.f, 33 / 255.f, 1};
    float shadowOffsetX = 0, shadowOffsetY = 0, shadowDilate = 1, shadowSoftness = 1;
    // Unity anchors are fractions from the bottom left. Height uses CanvasScaler units.
    struct Box { float left,right,anchorY,height; };
    Box Layout()const{
        const float half=width/200.f;
        return {x/100.f-half,x/100.f+half,y/100.f,size*(topAligned?120.f/42.f:2.5f)};
    }
    bool operator==(const SubtitleLineStyle&) const = default;
};

}
