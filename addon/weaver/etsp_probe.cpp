// Read-only probe of BOE's eye-tracking library (Runtime_BOE_18NBSDK_ETSP.dll, as used by Lenovo 3D Studio
// through BOE.SOT). Prints the panel's lens calibration and samples the tracked eye positions to measure jitter.
// Signatures come from BOE.SOT's EyeTrackingManager P/Invoke declarations.
#include <Windows.h>
#include <cmath>
#include <cstdio>
#include <vector>

using initET_t = int(__cdecl *)(const char *logpath, int posPredictDelay, int loglevel);
using voidbool_t = void(__cdecl *)(bool);
using void_t = void(__cdecl *)();
using getptr_t = int(__cdecl *)(void *);
using int_t = int(__cdecl *)();
using monitor_t = int(__cdecl *)(int *, int *, int *, int *, int *);

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "C:\\Program Files\\Lenovo\\Lenovo 3D Studio\\3D Studio\\3DStudio_Data\\Plugins\\x86_64";
	SetDllDirectoryA(dir);
	char path[MAX_PATH];
	std::snprintf(path, sizeof(path), "%s\\Runtime_BOE_18NBSDK_ETSP.dll", dir);
	HMODULE m = LoadLibraryA(path);
	if (!m) { std::printf("LoadLibrary failed (%lu)\n", GetLastError()); return 1; }
	auto initET = (initET_t)GetProcAddress(m, "BOE_ET_initET");
	auto openET = (voidbool_t)GetProcAddress(m, "BOE_ET_openET");
	auto closeET = (void_t)GetProcAddress(m, "BOE_ET_closeET");
	auto releaseET = (void_t)GetProcAddress(m, "BOE_ET_releaseET");
	auto getEyePoints = (getptr_t)GetProcAddress(m, "BOE_ET_getEyePoints");
	auto getDeviceParam = (getptr_t)GetProcAddress(m, "BOE_SP_getDeviceParam");
	auto getWholeMat = (getptr_t)GetProcAddress(m, "BOE_SP_getWholeMat");
	auto getSixthParam = (getptr_t)GetProcAddress(m, "BOE_SP_getSixthParam");
	auto getPD = (getptr_t)GetProcAddress(m, "BOE_ET_getPupillaryDistance");
	auto get3DMode = (int_t)GetProcAddress(m, "BOE_SP_get3DMode");
	auto monitorInfo = (monitor_t)GetProcAddress(m, "BOE_ET_get3DMonitorInfo");
	auto cameraState = (int_t)GetProcAddress(m, "BOE_ET_getCameraState");

	auto set3DMode = (voidbool_t)GetProcAddress(m, "BOE_SP_set3DMode");

	char logdir[MAX_PATH];
	GetTempPathA(MAX_PATH, logdir);
	std::printf("initET: %d\n", initET(logdir, 60, 0));
	openET(false);

	// The lens calibration comes from the panel over its serial link; wait for it, then try with 3D mode on.
	float dev[6] = {}, whole[6] = {}, pd = 0;
	double sixth[8] = {};
	bool switched = false;
	for (int i = 0; i < 40 && dev[0] == 0; ++i)
	{
		getDeviceParam(dev);
		if (dev[0] == 0 && i == 20 && get3DMode() == 0)
		{
			std::printf("params still zero after 2 s; switching 3D mode on to read them\n");
			set3DMode(true);
			switched = true;
		}
		Sleep(100);
	}
	std::printf("deviceParam rc=%d  pitch=%.6f pixel=%.6f placeheight=%.6f offset=%.6f angle=%.6f zadd=%.6f\n",
		getDeviceParam(dev), dev[0], dev[1], dev[2], dev[3], dev[4], dev[5]);
	std::printf("wholeMat    rc=%d  rot=(%.4f, %.4f, %.4f) pos=(%.4f, %.4f, %.4f)\n",
		getWholeMat(whole), whole[0], whole[1], whole[2], whole[3], whole[4], whole[5]);
	std::printf("sixthParam  rc=%d  pitch2=%.6f pixel2=%.6f placeheight2=%.6f angle2=%.6f offset2=%.6f [5]=%.6f refraction=%.1f/%.1f\n",
		getSixthParam(sixth), sixth[0], sixth[1], sixth[2], sixth[3], sixth[4], sixth[5], sixth[6], sixth[7]);
	std::printf("pupillary   rc=%d  %.2f\n", getPD(&pd), pd);
	int idx = 0, l = 0, r = 0, t = 0, b = 0;
	std::printf("monitor     rc=%d  index=%d rect=(%d,%d)-(%d,%d)\n", monitorInfo(&idx, &l, &r, &t, &b), idx, l, t, r, b);
	std::printf("3D mode=%d camera=%d\n", get3DMode(), cameraState());

	// Camera-to-panel calibration can arrive later than the lens values; give it a few seconds.
	for (int i = 0; i < 50 && whole[0] == 0 && whole[1] == 0 && whole[2] == 0 && whole[3] == 0 && whole[4] == 0 && whole[5] == 0; ++i)
	{
		Sleep(100);
		getWholeMat(whole);
		getSixthParam(sixth);
	}
	std::printf("wholeMat (after wait) rot=(%.4f, %.4f, %.4f) pos=(%.4f, %.4f, %.4f)\n", whole[0], whole[1], whole[2], whole[3], whole[4], whole[5]);
	std::printf("sixthParam (after wait) [0..7]=%.4f %.4f %.4f %.4f %.4f %.4f %.1f %.1f\n", sixth[0], sixth[1], sixth[2], sixth[3], sixth[4], sixth[5], sixth[6], sixth[7]);
	if (switched)
		set3DMode(false);
	if (argc > 2 && argv[2][0] == 'q')
	{
		closeET(); releaseET();
		return 0;
	}
	std::printf("\nSampling eyes for 6 s (sit still) ...\n");
	std::vector<float> xs, ys, zs;
	for (int i = 0; i < 300; ++i)
	{
		float p[9] = {};
		if (getEyePoints(p) == 1 && p[8] != 0)
		{
			xs.push_back(p[6]); ys.push_back(p[7]); zs.push_back(p[8]);
			if (i % 50 == 0)
				std::printf("  L(%.1f,%.1f,%.1f) R(%.1f,%.1f,%.1f) M(%.2f,%.2f,%.2f)\n", p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8]);
		}
		Sleep(20);
	}
	auto stats = [](const std::vector<float> &v, const char *n) {
		if (v.empty()) { std::printf("%s: no samples\n", n); return; }
		double mean = 0; for (float f : v) mean += f; mean /= v.size();
		double var = 0; float lo = v[0], hi = v[0];
		for (float f : v) { var += (f - mean) * (f - mean); lo = f < lo ? f : lo; hi = f > hi ? f : hi; }
		std::printf("%s: mean %.2f  stddev %.3f  range %.2f  (n=%zu)\n", n, mean, std::sqrt(var / v.size()), hi - lo, v.size());
	};
	stats(xs, "mid x"); stats(ys, "mid y"); stats(zs, "mid z");
	closeET();
	releaseET();
	return 0;
}
