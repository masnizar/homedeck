// The offline voice commands: fixed English phrases for ESP-SR MultiNet (speech commands, no internet).
// The command id MultiNet reports is the index in VOICE_CMDS; the phrase itself then goes through
// voice_answer(), the same as text from Google Speech, so both ways do exactly the same thing.
// Keep phrases plain words (no digits or punctuation): MultiNet matches what is spoken.
#include "ui.h"

const voice_cmd_t VOICE_CMDS[] = {
    // lights, fan, air conditioner (Home Assistant). Group names are shown through T(), phrases stay English.
    {N_("Devices"), "turn on the light"}, {N_("Devices"), "turn off the light"},
    {N_("Devices"), "turn on the living room light"}, {N_("Devices"), "turn off the living room light"},
    {N_("Devices"), "turn on the kitchen light"}, {N_("Devices"), "turn off the kitchen light"},
    {N_("Devices"), "turn on the bedroom light"}, {N_("Devices"), "turn off the bedroom light"},
    {N_("Devices"), "turn on the outside light"}, {N_("Devices"), "turn off the outside light"},
    {N_("Devices"), "turn on the fan"}, {N_("Devices"), "turn off the fan"},
    {N_("Devices"), "turn on the air conditioner"}, {N_("Devices"), "turn off the air conditioner"},
    // prayer
    {N_("Prayer"), "next prayer"}, {N_("Prayer"), "prayer times"},
    {N_("Prayer"), "when is subuh"}, {N_("Prayer"), "when is zohor"}, {N_("Prayer"), "when is asar"},
    {N_("Prayer"), "when is maghrib"}, {N_("Prayer"), "when is isyak"},
    // alarms
    {N_("Alarm"), "set alarm for four thirty"}, {N_("Alarm"), "set alarm for four forty five"},
    {N_("Alarm"), "set alarm for five o clock"}, {N_("Alarm"), "set alarm for five fifteen"},
    {N_("Alarm"), "set alarm for five thirty"}, {N_("Alarm"), "set alarm for five forty five"},
    {N_("Alarm"), "set alarm for six o clock"}, {N_("Alarm"), "set alarm for six fifteen"},
    {N_("Alarm"), "set alarm for six thirty"}, {N_("Alarm"), "set alarm for six forty five"},
    {N_("Alarm"), "set alarm for seven o clock"}, {N_("Alarm"), "set alarm for seven fifteen"},
    {N_("Alarm"), "set alarm for seven thirty"}, {N_("Alarm"), "set alarm for seven forty five"},
    {N_("Alarm"), "set alarm for eight o clock"}, {N_("Alarm"), "set alarm for eight thirty"},
    {N_("Alarm"), "set alarm for nine o clock"},
    {N_("Alarm"), "wake me up at subuh"}, {N_("Alarm"), "wake me up fifteen minutes before subuh"},
    {N_("Alarm"), "wake me up thirty minutes before subuh"}, {N_("Alarm"), "wake me up one hour before subuh"},
    {N_("Alarm"), "when is my alarm"}, {N_("Alarm"), "cancel all alarms"},
    {N_("Alarm"), "stop the alarm"}, {N_("Alarm"), "snooze"},
    // timer
    {N_("Timer"), "set timer for one minute"}, {N_("Timer"), "set timer for two minutes"},
    {N_("Timer"), "set timer for three minutes"}, {N_("Timer"), "set timer for five minutes"},
    {N_("Timer"), "set timer for ten minutes"}, {N_("Timer"), "set timer for fifteen minutes"},
    {N_("Timer"), "set timer for twenty minutes"}, {N_("Timer"), "set timer for twenty five minutes"},
    {N_("Timer"), "set timer for thirty minutes"}, {N_("Timer"), "set timer for forty five minutes"},
    {N_("Timer"), "set timer for one hour"}, {N_("Timer"), "cancel the timer"}, {N_("Timer"), "how much time is left"},
    // Quran
    {N_("Quran"), "play surah yasin"}, {N_("Quran"), "play surah al kahf"}, {N_("Quran"), "play surah al mulk"},
    {N_("Quran"), "play surah ar rahman"}, {N_("Quran"), "play surah al fatihah"}, {N_("Quran"), "play surah al waqiah"},
    {N_("Quran"), "stop the quran"},
    // today
    {N_("Today"), "good morning"}, {N_("Today"), "what time is it"}, {N_("Today"), "what is the date"},
    {N_("Today"), "what is the hijri date"}, {N_("Today"), "weather today"}, {N_("Today"), "will it rain"},
    {N_("Today"), "air quality"}, {N_("Today"), "next public holiday"}, {N_("Today"), "when is the school holiday"},
    {N_("Today"), "good night"},
    // shopping list
    {N_("Shopping"), "add milk to the shopping list"}, {N_("Shopping"), "add bread to the shopping list"},
    {N_("Shopping"), "add eggs to the shopping list"}, {N_("Shopping"), "add rice to the shopping list"},
    {N_("Shopping"), "add sugar to the shopping list"}, {N_("Shopping"), "add coffee to the shopping list"},
    {N_("Shopping"), "add water to the shopping list"}, {N_("Shopping"), "add fruit to the shopping list"},
};
const int VOICE_CMDS_N = sizeof VOICE_CMDS / sizeof VOICE_CMDS[0];

// Offline wake words: English WakeNet10 models of ESP-SR (the version measured on the ESP32-S31). The
// firmware carries the ones chosen in menuconfig (sdkconfig.defaults); the name is shown in Settings.
const voice_wake_t VOICE_WAKE[] = {
    {"Hi ESP", "wn10_hiesp"}, {"Hey Buddy", "wn10_en_heybuddy"}, {"Hey Nova", "wn10_heynova"}, {"Sophia", "wn10_sophia"},
};
const int VOICE_WAKE_N = sizeof VOICE_WAKE / sizeof VOICE_WAKE[0];
