#pragma once
// Made by tools/prepare-formant-art.py. Panel pixels unless noted.

namespace SceneData
{
    constexpr int labelsTop = 600;
    constexpr int formantX = 500, formantY = 870;
    constexpr float trackLeft = 540.040f, trackRight = 789.960f, trackY = 962.0f, trackHeight = 12.0f;
    constexpr float thumbBoxW = 60.0f, thumbBoxH = 80.0f, thumbDetail = 2.0f;
    constexpr int logoRows = 673;
    constexpr float wipeEnd = 5.0200f;
    constexpr float searchW = 600.0f, searchH = 70.0f, searchPad = 40.0f, searchCentreX = 664.0f, searchCentreY = 330.0f, searchDetail = 2.0f;
    constexpr float textX = 106.0f, checkX = 594.0f, checkBox = 70.0f;
    constexpr const char* word = "create formant";
    constexpr float letterRight[] = { 0.00f, 16.00f, 26.54f, 42.40f, 58.39f, 67.55f, 83.61f, 91.48f, 101.84f, 117.81f, 128.36f, 153.32f, 169.04f, 185.59f, 194.75f };
    constexpr float letterTime[] = { 7.8200f, 7.9177f, 8.0032f, 8.1238f, 8.2039f, 8.3164f, 8.4170f, 8.6160f, 8.7266f, 8.8042f, 8.9095f, 8.9894f, 9.0708f, 9.1755f };
    constexpr float popTime = 5.5200f, typeStart = 7.8200f, typed = 9.3084f;
}
