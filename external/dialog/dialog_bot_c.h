/* Dialog Bot SDK — C ABI for static linking.
 * Copyright (c) 2026 Johan Ehrendahl. All rights reserved.
 *
 * Link with dialog_bot.lib (sdk/lib/win32 or sdk/lib/x64). No httplib needed.
 * Strings returned by dialog_bot_request() are owned by the caller and must be
 * released with dialog_bot_free().
 */
#ifndef DIALOG_BOT_C_H
#define DIALOG_BOT_C_H

#ifdef __cplusplus
extern "C" {
#endif

#if defined(DIALOG_BOT_STATIC)
  #define DIALOG_BOT_API
#elif defined(_WIN32) && defined(DIALOG_BOT_BUILDING)
  #define DIALOG_BOT_API __declspec(dllexport)
#elif defined(_WIN32)
  #define DIALOG_BOT_API __declspec(dllimport)
#else
  #define DIALOG_BOT_API
#endif

typedef void* DialogBotHandle;

DIALOG_BOT_API DialogBotHandle dialog_bot_create(const char* host, const char* token, int https);
DIALOG_BOT_API void dialog_bot_destroy(DialogBotHandle bot);
DIALOG_BOT_API char* dialog_bot_request(DialogBotHandle bot, const char* method,
                                        const char* path, const char* jsonBody);
DIALOG_BOT_API void dialog_bot_free(char* value);
DIALOG_BOT_API char* dialog_bot_post_local(const char* host, int port,
                                           const char* path, const char* jsonBody);
DIALOG_BOT_API char* dialog_bot_local_request(const char* host, int port, const char* method,
                                              const char* path, const char* jsonBody);
DIALOG_BOT_API const char* dialog_bot_version(void);

#ifdef __cplusplus
}
#endif

#endif /* DIALOG_BOT_C_H */
