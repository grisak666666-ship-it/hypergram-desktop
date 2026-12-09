/*
This file is part of HyperGram Desktop (based on Telegram Desktop).

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "settings/settings_type.h"

namespace Window {
class Controller;
class SessionController;
} // namespace Window

namespace Settings {

[[nodiscard]] Type HyperGramHubId();

} // namespace Settings

namespace HyperGram {

void OpenHub(not_null<Window::SessionController*> controller);
void ShowCommandPalette(not_null<Window::SessionController*> controller);
void ShowAiConfigBox(not_null<Window::SessionController*> controller);
void TriggerPanicMode(Window::Controller *window = nullptr);

} // namespace HyperGram
