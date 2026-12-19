// SPDX-License-Identifier: MPL-2.0
// weles_home.hpp — where Weles keeps what it saves. On its own: ~/.config/weles (weles.conf, themes/, keys.json, the
// assistant's key), ~/.cache/weles, and "weles" for its icon, desktop entry and keyring entries. Inside ZORIA
// (WELES_ZORIA, or WELES_HOME_ZORIA for ZORIA's editor-alone build) it keeps the places it always had there:
// ~/.config/zoria/weles.conf, ~/.config/zoria/weles/, ~/.cache/zoria, and "zoria-weles".
#pragma once
#if defined(WELES_ZORIA) || defined(WELES_HOME_ZORIA)
#define WELES_HOME "zoria"           // QSettings organisation, the config folder of the assistant's key, the cache
#define WELES_DIR "zoria/weles"      // themes/ and keys.json, under ~/.config
#define WELES_ID "zoria-weles"       // icon, desktop entry, keyring service
constexpr bool welesZoriaHome = true;
#else
#define WELES_HOME "weles"
#define WELES_DIR "weles"
#define WELES_ID "weles"
constexpr bool welesZoriaHome = false;
#endif
