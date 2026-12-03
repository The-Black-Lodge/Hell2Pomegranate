// Hell2Pomegranate platform seam for Tolk (https://github.com/xiaoxiao921/tolk @ 91e9aec, the screen-reader library
// Hell2Modding's rom.tolk links on Windows). Same names and shapes as the functions Hell2Modding calls; on macOS they
// speak through VoiceOver (accessibility announcements) when it's running, and through AVSpeechSynthesizer otherwise,
// as Tolk falls back to SAPI when Tolk_TrySAPI(true) is set. Strings are wchar_t (UTF-32 on macOS).
#pragma once

#include <cwchar>

extern "C"
{
	void Tolk_Load();
	bool Tolk_IsLoaded();
	void Tolk_Unload();
	void Tolk_TrySAPI(bool trySAPI);
	// The active screen reader's name ("VoiceOver"), or nullptr when none is running.
	const wchar_t* Tolk_DetectScreenReader();
	bool Tolk_Output(const wchar_t* str, bool interrupt = false);
	bool Tolk_Silence();
}
