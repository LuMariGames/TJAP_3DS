#include "common.h"

// 画面・音の時刻に使う時計。ホーム画面・スリープ・キーボードを開いている間と、本体ごと止まっていた間は進めない。
//
// ・ホーム画面やスリープは本体から知らせが来るので、time_hold / time_release で止める
// ・Rosalina メニューなどは、知らせなしにアプリの全スレッドを止める(本体の時計だけが進む)。
//   優先度の高いスレッドで短い間隔で時計を読み続け、それが長く途切れたら、止まっていたとみなしてその分を引く。
//   重い処理やSDカードの読み込みではこのスレッドは止まらないので、間違えない

#define BEAT_NS    (40 * 1000 * 1000LL)
#define FROZEN_SEC 0.25		// 音楽の先読み(4 バッファ)より短く、BEAT_NS より十分長く

static LightLock g_lock;
static u64 g_skip = 0;		// 止まっていた分(引く)
static u64 g_beat = 0;		// 最後に時計を読んだ時刻(0 = まだ)
static u64 g_hold = 0;		// 止めている時の時刻(0 = 動いている)
static bool g_frozen = false;	// 本体ごと止まっていた(time_take_frozen で消える)
static volatile bool g_quit = false;
static Thread g_thread = NULL;

static u64 tick_now() {
	LightLock_Lock(&g_lock);
	u64 r = g_hold;
	if (r == 0) {
		const u64 now = svcGetSystemTick();
		if (g_thread != NULL && g_beat != 0 && now - g_beat > (u64)(FROZEN_SEC * SYSCLOCK_ARM11)) {
			g_skip += now - g_beat;
			g_frozen = true;
		}
		g_beat = now;
		r = now - g_skip;
	}
	LightLock_Unlock(&g_lock);
	return r;
}

double sys_time() {
	return (double)tick_now() / (double)SYSCLOCK_ARM11;
}

static void beat_thread(void*) {
	while (!g_quit) {
		tick_now();
		svcSleepThread(BEAT_NS);
	}
}

void time_init() {
	LightLock_Init(&g_lock);
	g_quit = false;
	g_thread = threadCreate(beat_thread, NULL, 4 * 1024, 0x19, -2, false);	// 作れなければ、本体ごと止まった時の調整だけしない
}

void time_exit() {
	time_release();
	if (g_thread == NULL) return;
	g_quit = true;
	threadJoin(g_thread, U64_MAX);
	threadFree(g_thread);
	g_thread = NULL;
}

void time_hold() {
	const u64 t = tick_now();
	LightLock_Lock(&g_lock);
	if (g_hold == 0) g_hold = t;
	LightLock_Unlock(&g_lock);
}

void time_release() {
	LightLock_Lock(&g_lock);
	if (g_hold != 0) {
		const u64 now = svcGetSystemTick();
		g_skip = now - g_hold;
		g_beat = now;
		g_hold = 0;
	}
	LightLock_Unlock(&g_lock);
}

bool time_take_frozen() {
	tick_now();
	LightLock_Lock(&g_lock);
	const bool r = g_frozen;
	g_frozen = false;
	LightLock_Unlock(&g_lock);
	return r;
}
