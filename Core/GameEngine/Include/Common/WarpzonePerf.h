// Warpzone: frame timing log for device tuning. CNC_PERF_LOG=1 prints every 5 s to stderr
// (logcat tag GeneralsX on Android), CNC_PERF_LOG=<path> appends to that file (logd drops lines
// on a busy device): fps, the worst frame and the average milliseconds per frame of each section.
// Sections: WZ_PERF("name"); in a block times the rest of that block. Off (one branch) unless set.
#pragma once
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace WarpzonePerf
{
enum { MAX_SECTIONS = 96 };
inline bool enabled()
{
	static const bool on = getenv("CNC_PERF_LOG") != nullptr;
	return on;
}
inline double nowMs()
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline const char *g_name[MAX_SECTIONS];
inline double g_sum[MAX_SECTIONS];
inline double g_frame[MAX_SECTIONS];	// this frame only (hitch report)
inline int g_count = 0;
inline int section(const char *name)
{
	if (g_count >= MAX_SECTIONS)
		return MAX_SECTIONS - 1;
	g_name[g_count] = name;
	return g_count++;
}

struct Scope
{
	int s; double t0;
	explicit Scope(int sec) : s(sec), t0(enabled() ? nowMs() : 0.0) {}
	~Scope() { stop(); }
	void stop() { if (enabled() && s >= 0) { const double d = nowMs() - t0; g_sum[s] += d; g_frame[s] += d; s = -1; } }
};

// once per main-loop iteration
inline void frameEnd()
{
	if (!enabled())
		return;
	static double start = nowMs(), last = start, worst = 0.0;
	static int frames = 0;
	const double t = nowMs();
	static FILE *out = strchr(getenv("CNC_PERF_LOG"), '/') ? fopen(getenv("CNC_PERF_LOG"), "a") : nullptr;
	char line[2048];
	if (t - last > 50.0)
	{
		// a hitch: the sections that took more than 5 ms of it
		int len = snprintf(line, sizeof(line), "[hitch] %.0f ms:", t - last);
		for (int i = 0; i < g_count && len < (int)sizeof(line) - 40; ++i)
			if (g_frame[i] > 5.0)
				len += snprintf(line + len, sizeof(line) - len, " %s %.0f", g_name[i], g_frame[i]);
		fprintf(out ? out : stderr, "%s\n", line);
	}
	for (double &v : g_frame) v = 0.0;
	if (t - last > worst) worst = t - last;
	last = t;
	++frames;
	if (t - start < 5000.0)
		return;
	int len = snprintf(line, sizeof(line), "[perf] fps %.1f worst %.1f ms |", frames * 1000.0 / (t - start), worst);
	for (int i = 0; i < g_count && len < (int)sizeof(line) - 40; ++i)
		len += snprintf(line + len, sizeof(line) - len, " %s %.2f", g_name[i], g_sum[i] / frames);
	fprintf(out ? out : stderr, "%s\n", line);
	if (out) fflush(out);
	for (double &v : g_sum) v = 0.0;
	start = t; frames = 0; worst = 0.0;
}
}

#define WZ_PERF_CAT2(a, b) a##b
#define WZ_PERF_CAT(a, b) WZ_PERF_CAT2(a, b)
#define WZ_PERF_ID(name) ([]{ static const int id = WarpzonePerf::section(name); return id; }())
#define WZ_PERF(name) static const int WZ_PERF_CAT(wzPerfId, __LINE__) = WarpzonePerf::section(name); \
	WarpzonePerf::Scope WZ_PERF_CAT(wzPerfScope, __LINE__)(WZ_PERF_CAT(wzPerfId, __LINE__))
