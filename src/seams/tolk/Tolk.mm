// Hell2Pomegranate platform seam for Tolk: see Tolk.h.
#include "tolk/Tolk.h"

#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>

#include <atomic>

namespace
{
	std::atomic<bool> g_loaded{false};
	std::atomic<bool> g_try_sapi{false};
	AVSpeechSynthesizer* g_synth = nil;

	NSString* to_nsstring(const wchar_t* str)
	{
		if (!str)
		{
			return nil;
		}
		return [[NSString alloc] initWithBytes:str length:wcslen(str) * sizeof(wchar_t) encoding:NSUTF32LittleEndianStringEncoding];
	}

	bool voiceover_running()
	{
		return NSWorkspace.sharedWorkspace.voiceOverEnabled;
	}

	// AppKit and AVSpeechSynthesizer are used from the main thread; mods call from the game's Lua (main thread), but
	// don't rely on it.
	void on_main(dispatch_block_t block)
	{
		if (NSThread.isMainThread)
		{
			block();
		}
		else
		{
			dispatch_async(dispatch_get_main_queue(), block);
		}
	}
} // namespace

extern "C"
{
	void Tolk_Load()
	{
		g_loaded = true;
	}

	bool Tolk_IsLoaded()
	{
		return g_loaded;
	}

	void Tolk_Unload()
	{
		Tolk_Silence();
		g_loaded = false;
	}

	void Tolk_TrySAPI(bool trySAPI)
	{
		g_try_sapi = trySAPI;
	}

	const wchar_t* Tolk_DetectScreenReader()
	{
		if (voiceover_running())
		{
			return L"VoiceOver";
		}
		return g_try_sapi ? L"AVSpeechSynthesizer" : nullptr;
	}

	bool Tolk_Output(const wchar_t* str, bool interrupt)
	{
		NSString* text = to_nsstring(str);
		if (!g_loaded || text.length == 0)
		{
			return false;
		}
		if (voiceover_running())
		{
			on_main(^{
				id element = NSApp.mainWindow ?: NSApp.keyWindow ?: (id)NSApp;
				NSAccessibilityPostNotificationWithUserInfo(element,
				                                            NSAccessibilityAnnouncementRequestedNotification,
				                                            @{
					                                            NSAccessibilityAnnouncementKey: text,
					                                            NSAccessibilityPriorityKey: interrupt ? @(NSAccessibilityPriorityHigh) : @(NSAccessibilityPriorityMedium),
				                                            });
			});
			return true;
		}
		if (!g_try_sapi)
		{
			return false;
		}
		on_main(^{
			if (!g_synth)
			{
				g_synth = [[AVSpeechSynthesizer alloc] init];
			}
			if (interrupt)
			{
				[g_synth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
			}
			[g_synth speakUtterance:[AVSpeechUtterance speechUtteranceWithString:text]];
		});
		return true;
	}

	bool Tolk_Silence()
	{
		if (!g_loaded)
		{
			return false;
		}
		on_main(^{
			[g_synth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
			// VoiceOver has no API to stop an announcement; an empty high-priority one cuts the current speech short.
			if (voiceover_running())
			{
				id element = NSApp.mainWindow ?: NSApp.keyWindow ?: (id)NSApp;
				NSAccessibilityPostNotificationWithUserInfo(element,
				                                            NSAccessibilityAnnouncementRequestedNotification,
				                                            @{
					                                            NSAccessibilityAnnouncementKey: @" ",
					                                            NSAccessibilityPriorityKey: @(NSAccessibilityPriorityHigh),
				                                            });
			}
		});
		return true;
	}
}
