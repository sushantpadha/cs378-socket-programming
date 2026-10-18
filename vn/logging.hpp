#pragma once

// logging stuff
// 0 = errors, 1 = + info (default), 2 = + debug
inline int g_log_level = 1;

#define LOG_AT(lvl, tag, ...) ((g_log_level >= (lvl)) ? (void)(fprintf(stderr, tag __VA_ARGS__), fputc('\n', stderr)) : (void)0)
#define LOG_OUT(...) (fprintf(stdout, __VA_ARGS__), fputc('\n', stdout))
#define LOG_ERR(...) LOG_AT(0, "[ERR] ", __VA_ARGS__)
#define LOG_INF(...) LOG_AT(1, "[INF] ", __VA_ARGS__)
#define LOG_DBG(...) LOG_AT(2, "[DBG] ", __VA_ARGS__)
