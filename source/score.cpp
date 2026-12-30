#include "score.h"
#include "select.h"
#include "util.h"
#include "audio.h"
#include <stdio.h>

static std::vector<SongScore> g_scores;

void score_reset(size_t song_count) {
	g_scores.assign(song_count, SongScore());
	for (size_t i = 0; i < g_scores.size(); i++) g_scores[i].loaded = false;
}

static std::string score_path(const SongEntry& s) {
	return path_join(s.dir, s.file) + ".score.ini";
}

// ---- INI(Shift_JIS のまま行単位で扱う。知らない行はそのまま残す)

static bool read_lines(const std::string& path, std::vector<std::string>& lines) {

	lines.clear();
	std::string raw;
	if (!read_whole_file(path, raw, 1024 * 1024)) return false;
	size_t p = raw.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;	// BOM
	while (p < raw.size()) {
		size_t e = raw.find('\n', p);
		if (e == std::string::npos) e = raw.size();
		std::string l = raw.substr(p, e - p);
		if (!l.empty() && l[l.size() - 1] == '\r') l.erase(l.size() - 1);
		lines.push_back(l);
		p = e + 1;
	}
	return true;
}

static bool is_section(const std::string& l, std::string* name) {
	size_t b = l.find_first_not_of(" \t");
	if (b == std::string::npos || l[b] != '[') return false;
	size_t e = l.find(']', b);
	if (e == std::string::npos) return false;
	if (name) *name = l.substr(b + 1, e - b - 1);
	return true;
}

// section 内の key の値を探す。見つかれば行番号
static int find_key(const std::vector<std::string>& lines, const char* section, const char* key, std::string* value) {

	std::string cur;
	size_t klen = strlen(key);
	for (size_t i = 0; i < lines.size(); i++) {
		std::string name;
		if (is_section(lines[i], &name)) { cur = name; continue; }
		if (cur != section) continue;
		size_t b = lines[i].find_first_not_of(" \t");
		if (b == std::string::npos) continue;
		if (lines[i].compare(b, klen, key) == 0 && b + klen < lines[i].size() && lines[i][b + klen] == '=') {
			if (value) *value = lines[i].substr(b + klen + 1);
			return (int)i;
		}
	}
	return -1;
}

static long long get_int(const std::vector<std::string>& lines, const char* section, const char* key, long long def) {
	std::string v;
	if (find_key(lines, section, key, &v) < 0) return def;
	return strtoll(v.c_str(), NULL, 10);
}

// 範囲の外の値(手で書き換えたなど)は 0 とみなす。そのまま使うと、以後の記録が残らなくなる
#define HISCORE_LIMIT 999999999LL
static long long get_range(const std::vector<std::string>& lines, const char* section, const char* key, long long max) {
	const long long v = get_int(lines, section, key, 0);
	return v >= 0 && v <= max ? v : 0;
}

static void set_value(std::vector<std::string>& lines, const char* section, const char* key, const std::string& value) {

	int i = find_key(lines, section, key, NULL);
	std::string line = std::string(key) + "=" + value;
	if (i >= 0) {
		lines[i] = line;
		return;
	}
	// セクションの最後の空でない行の後ろに足す。セクションが無ければ末尾に作る
	int sec = -1, last = -1;
	std::string cur;
	for (size_t k = 0; k < lines.size(); k++) {
		std::string name;
		if (is_section(lines[k], &name)) {
			cur = name;
			if (cur == section) { sec = (int)k; last = (int)k; }
			continue;
		}
		if (cur == section && lines[k].find_first_not_of(" \t") != std::string::npos) last = (int)k;
	}
	if (sec < 0) {
		if (!lines.empty() && !lines.back().empty()) lines.push_back("");
		lines.push_back(std::string("[") + section + "]");
		lines.push_back(line);
		return;
	}
	lines.insert(lines.begin() + last + 1, line);
}

static void set_int(std::vector<std::string>& lines, const char* section, const char* key, long long v) {
	char buf[32];
	snprintf(buf, sizeof(buf), "%lld", v);
	set_value(lines, section, key, buf);
}

static bool write_lines(const std::string& path, const std::vector<std::string>& lines) {

	std::string data;
	for (size_t i = 0; i < lines.size(); i++) data += lines[i] + "\r\n";
	return write_file_safe(path, data);
}

// ---- 読み込み

static void load_score(const SongEntry& s, SongScore& sc) {

	std::vector<std::string> lines;
	read_lines(score_path(s), lines);
	for (int c = 0; c < COURSE_NUM; c++) {
		char k[16];
		snprintf(k, sizeof(k), "HiScore%d", c + 1);
		sc.hiscore[c] = (int)get_range(lines, "HiScore.Drums", k, HISCORE_LIMIT);
		snprintf(k, sizeof(k), "Crown%d", c + 1);
		sc.crown[c] = (int)get_range(lines, "HiScore.Drums", k, CROWN_DONDAFULL);
	}
}

// ---- 裏で全曲分を読むスレッド
static Thread g_loader = NULL;
static volatile bool g_loader_quit = false;
static int g_loader_prio_req = -1;		// 先に読んでほしい曲(選曲画面のカーソル付近)
static volatile int g_loader_hold = 0;		// 0 = 普通、1 = 控えめ(曲を流している)、2 = 止める(曲を開いている)

static volatile bool g_loader_paused = false;	// 演奏中(読み込み・演奏・結果の画面)は止める
static volatile bool g_loader_blocked = false;	// キーボードを開く間は止める
static volatile bool g_loader_idle = true;
void score_loader_block(bool on) { g_loader_blocked = on; }
bool score_loader_idle() { return g_loader == NULL || g_loader_idle; }
void score_loader_hold(int level) { g_loader_hold = level; }
void score_loader_pause(bool pause) { g_loader_paused = pause; }
int score_loader_hold_level() { return g_loader_hold; }

static void loader_thread(void*) {

	size_t n = g_scores.size();
	size_t next = 0;
	int low_wait = 0;
	while (!g_loader_quit) {
		// 曲を開いている間は読まない(SDカードの読み込みを取り合って曲の読み込みが遅くなるため)
		// 演奏中も読まない(演奏を重くしない)
		if (g_loader_hold >= 2 || g_loader_paused || g_loader_blocked) {
			g_loader_idle = true;
			svcSleepThread(10 * 1000 * 1000LL);
			continue;
		}
		g_loader_idle = false;
		// 流している曲の先読みが残り少ない時は、増えるまで待つ
		if (music_lead() < 3 && low_wait < 200) {
			low_wait++;
			svcSleepThread(10 * 1000 * 1000LL);
			continue;
		}
		low_wait = 0;
		// カーソル付近の曲を優先し、なければ先頭から順に
		int id = -1;
		int pr = g_loader_prio_req;
		if (pr >= 0) {
			for (int d = 0; d < 12 && id < 0; d++) {
				int a = pr + d, b = pr - d;
				if (a < (int)n && !g_scores[a].loaded) id = a;
				else if (b >= 0 && !g_scores[b].loaded) id = b;
			}
		}
		while (id < 0 && next < n) {
			if (!g_scores[next].loaded) id = (int)next;
			next++;
		}
		if (id < 0) break;		// 全部読んだ
		SongScore tmp;
		load_score(g_songs[id], tmp);
		if (!g_scores[id].loaded) {		// 演奏の記録で先に埋まっていなければ
			for (int c = 0; c < COURSE_NUM; c++) {
				g_scores[id].hiscore[c] = tmp.hiscore[c];
				g_scores[id].crown[c] = tmp.crown[c];
			}
			__sync_synchronize();
			g_scores[id].loaded = true;
		}
		// 曲を流している間は間をあけて読む(曲のデコードがSDカードを読めるように)
		if (g_loader_hold == 1 || music_is_open()) {
			bool near_cursor = pr >= 0 && id >= pr - 12 && id <= pr + 12;	// 選曲画面に出ている曲は早めに
			svcSleepThread((near_cursor ? 5 : 40) * 1000 * 1000LL);
		}
	}
	g_loader_idle = true;
}

static bool g_loader_enabled = true;
void score_enable_loader(bool on) { g_loader_enabled = on; }

void score_start_loader() {

	score_stop_loader();
	if (g_scores.empty() || !g_loader_enabled) return;
	g_loader_quit = false;
	s32 prio = 0x30;
	g_loader_idle = false;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	g_loader = threadCreate(loader_thread, NULL, 32 * 1024, prio + 1 < 0x3F ? prio + 1 : 0x3F, -2, false);
}

void score_loader_quit() { g_loader_quit = true; }		// 待たずに、やめるように知らせるだけ

void score_stop_loader() {
	if (g_loader == NULL) return;
	g_loader_quit = true;
	threadJoin(g_loader, U64_MAX);
	threadFree(g_loader);
	g_loader = NULL;
}

const SongScore* score_peek(int song_id) {

	if (song_id < 0 || song_id >= (int)g_scores.size()) return NULL;
	SongScore& sc = g_scores[song_id];
	if (!sc.loaded) {
		g_loader_prio_req = song_id;
		return NULL;
	}
	__sync_synchronize();
	return &sc;
}

int score_crown_of(const GameResult& r) {
	if (!r.cleared) return CROWN_NONE;
	if (r.bad > 0 || r.mine > 0) return CROWN_CLEAR;	// 爆弾・導火線の爆発もコンボが切れる(OpenTaiko と同じ)
	return r.nice == 0 ? CROWN_DONDAFULL : CROWN_FULLCOMBO;
}

// ---- 記録

// 書き込みは SD カードの状態によって時間がかかるので、裏のスレッドで行う(結果画面の表示を止めないため)
struct SaveJob {
	SongEntry song;
	int song_id, course;
	GameResult r;
	SongScore after;		// 書いた後の記録
	bool new_record;
	bool ok;		// 書けた
	volatile bool done;
};
static SaveJob g_save;
static Thread g_saver = NULL;

static void save_job(SaveJob& job) {

	const SongEntry& s = job.song;
	const int course = job.course;
	const GameResult& r = job.r;
	std::string path = score_path(s);
	std::vector<std::string> lines;
	recover_file(path);
	bool readable = read_lines(path, lines);
	for (int i = 0; i < 3 && !readable; i++) {
		if (!file_exists(path)) readable = true;	// 初めての記録
		else {
			svcSleepThread(100 * 1000 * 1000LL);
			readable = read_lines(path, lines);
		}
	}

	const char* F = "File";
	const char* H = "HiScore.Drums";
	if (find_key(lines, F, "Title", NULL) < 0) set_value(lines, F, "Title", utf8_to_sjis(s.title));
	set_int(lines, F, "PlayCountDrums", get_range(lines, F, "PlayCountDrums", HISCORE_LIMIT) + 1);
	if (r.cleared) set_int(lines, F, "ClearCountDrums", get_range(lines, F, "ClearCountDrums", HISCORE_LIMIT) + 1);

	// その曲で一番良かった演奏の詳細(TJAPlayer3 と同じく、コースによらず1つ)
	if (r.score > get_range(lines, H, "Score", HISCORE_LIMIT)) {
		set_int(lines, H, "Score", r.score);
		set_int(lines, H, "Perfect", r.perfect);
		set_int(lines, H, "Great", 0);
		set_int(lines, H, "Good", r.nice);
		set_int(lines, H, "Poor", 0);
		set_int(lines, H, "Miss", r.bad);
		set_int(lines, H, "MaxCombo", r.max_combo);
		set_int(lines, H, "TotalChips", r.perfect + r.nice + r.bad);
	}

	char k[16];
	snprintf(k, sizeof(k), "HiScore%d", course + 1);
	long long old_hi = get_range(lines, H, k, HISCORE_LIMIT);
	bool new_record = r.score > old_hi;
	if (new_record) set_int(lines, H, k, r.score);

	int crown = score_crown_of(r);
	snprintf(k, sizeof(k), "Crown%d", course + 1);
	long long old_crown = get_range(lines, H, k, CROWN_DONDAFULL);
	if (crown > old_crown) set_int(lines, H, k, crown);

	job.ok = readable && write_lines(path, lines);	// あるのに読めない時は上書きしない(前の記録を消さない)

	// 表示用の記録も更新
	for (int c = 0; c < COURSE_NUM; c++) {
		snprintf(k, sizeof(k), "HiScore%d", c + 1);
		job.after.hiscore[c] = (int)get_range(lines, H, k, HISCORE_LIMIT);
		snprintf(k, sizeof(k), "Crown%d", c + 1);
		job.after.crown[c] = (int)get_range(lines, H, k, CROWN_DONDAFULL);
	}
	job.new_record = new_record;
}

// 表示用の記録も更新
static void save_apply() {

	if (g_save.song_id >= (int)g_scores.size()) return;
	SongScore& sc = g_scores[g_save.song_id];
	for (int c = 0; c < COURSE_NUM; c++) {	// ファイルを読めなかった時に、分かっている記録を消さない
		sc.hiscore[c] = std::max(sc.loaded ? sc.hiscore[c] : 0, g_save.after.hiscore[c]);
		sc.crown[c] = std::max(sc.loaded ? sc.crown[c] : 0, g_save.after.crown[c]);
	}
	__sync_synchronize();
	sc.loaded = true;
}

static void save_thread(void*) {
	save_job(g_save);
	__sync_synchronize();
	g_save.done = true;
}

bool score_record_begin(int song_id, int course, const GameResult& r) {

	score_record_finish();
	if (song_id < 0 || song_id >= (int)g_songs.size() || course < 0 || course >= COURSE_NUM) return false;
	g_save.song = g_songs[song_id];
	g_save.song_id = song_id;
	g_save.course = course;
	g_save.r = r;
	g_save.done = false;
	// ハイスコアを更新したかは、選曲画面で読んだ記録があればすぐに分かる
	const bool known = song_id < (int)g_scores.size() && g_scores[song_id].loaded;
	const bool rec = known && r.score > g_scores[song_id].hiscore[course];

	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	g_saver = threadCreate(save_thread, NULL, 32 * 1024, prio + 1 < 0x3F ? prio + 1 : 0x3F, -2, false);
	if (g_saver == NULL) {		// スレッドを作れない時は、その場で書く
		save_thread(NULL);
		save_apply();
		return g_save.new_record;
	}
	return rec;
}

bool score_record_poll(bool* new_record, bool* ok) {

	if (g_saver == NULL || !g_save.done) return false;
	score_record_finish();
	*new_record = g_save.new_record;
	*ok = g_save.ok;
	return true;
}

bool score_record_busy() { return g_saver != NULL; }

void score_record_finish() {

	if (g_saver == NULL) return;
	threadJoin(g_saver, U64_MAX);
	threadFree(g_saver);
	g_saver = NULL;
	save_apply();
}
