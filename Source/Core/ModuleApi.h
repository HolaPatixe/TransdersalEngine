#pragma once

#if defined(_WIN32)
#define TD_EXPORT __declspec(dllexport)
#define TD_IMPORT __declspec(dllimport)
#else
#define TD_EXPORT
#define TD_IMPORT
#endif

#if defined(TRANSDERSAL_CORE_BUILD)
#define TD_CORE_API TD_EXPORT
#else
#define TD_CORE_API TD_IMPORT
#endif

#if defined(TRANSDERSAL_ASSETS_BUILD)
#define TD_ASSETS_API TD_EXPORT
#else
#define TD_ASSETS_API TD_IMPORT
#endif

#if defined(TRANSDERSAL_PROJECT_BUILD)
#define TD_PROJECT_API TD_EXPORT
#else
#define TD_PROJECT_API TD_IMPORT
#endif

#if defined(TRANSDERSAL_EDITOR_BUILD)
#define TD_EDITOR_API TD_EXPORT
#else
#define TD_EDITOR_API TD_IMPORT
#endif

#if defined(TRANSDERSAL_GRAPHICS_BUILD)
#define TD_GRAPHICS_API TD_EXPORT
#else
#define TD_GRAPHICS_API TD_IMPORT
#endif

#if defined(TRANSDERSAL_GAMEPLAY_BUILD)
#define TD_GAMEPLAY_API TD_EXPORT
#else
#define TD_GAMEPLAY_API TD_IMPORT
#endif

#if defined(TRANSDERSAL_PLUGIN_BUILD)
#define TD_PLUGIN_API TD_EXPORT
#else
#define TD_PLUGIN_API TD_IMPORT
#endif

#if defined(TRANSDERSAL_AUDIO_BUILD)
#define TD_AUDIO_API TD_EXPORT
#else
#define TD_AUDIO_API TD_IMPORT
#endif
