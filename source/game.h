#pragma once
#include "common.h"
#include "tja.h"

struct GameResult {
	int score;
	int perfect;
	int nice;
	int bad;
	int mine;		// 叩いた爆弾と、爆発した導火線の数
	int roll;
	int max_combo;
	bool cleared;
};

enum GAME_LOAD_RESULT {
	GAME_OK = 0,
	GAME_CHART_ERROR,
	GAME_WAVE_NOT_FOUND,
	GAME_WAVE_NOT_OGG,
};

int game_load(const SongEntry& song, int course);	// 譜面と音源を読み込む
// 裏のスレッドで読み込む(選曲画面の曲を止める・設定の保存も含む)。読み終わるまで game_load_poll は false
bool game_load_begin(const SongEntry& song, int course);
bool game_load_poll(int* result);					// 読み終わったら true(result に GAME_LOAD_RESULT)
const std::string& game_error_file();			// 見つからない・読めない音楽ファイルの名前(WAVE:)
void game_draw_loading();							// 読み込み中の上画面
void game_restart();								// はじめから
void game_unload();									// 音楽スレッドを止めて解放

// 1フレーム分の進行と上画面の描画。don/katsu はこのフレームの入力回数
void game_update(int don, int katsu);
void game_set_paused(bool paused);
void game_suspend();	// ホーム画面へ行く・ふたを閉じる直前に呼ぶ(時計と音を止める)。戻ったら game_set_paused(true) でポーズにする
bool game_is_paused();
void game_rewind_music();	// ポーズ中に呼ぶ。音楽だけ先に進んでしまった時に、止めた時刻から流し直せるようにする
float game_fade_alpha();	// 結果画面へ移る時の暗転の濃さ(0〜1)。上画面は game_update が描く
double game_anim_time();		// 飾りの動き(背景の流れ・炎など)に使う時刻(秒)。ポーズ中は止まる
bool game_is_finished();
void game_get_result(GameResult* r);

// リザルト画面(上画面)
void game_draw_result();
// リザルト画面に出す王冠と記録更新(saved: 記録したか。オートでは記録しない)
void game_set_result_error();	// 成績を書けなかった(SD カードの空きが無いなど)
void game_set_result_info(int crown, bool new_record, bool saved);

// れんしゅう(とくしゅ)
bool game_is_practice();
// ポーズ中の下画面。戻り値 0: 再開 1: はじめから 2: 曲選択へ -1: なし
int game_practice_window(const touchPosition& tp, u32 kDown, u32 kRepeat);
void game_practice_prepare_resume();	// 再開の前(カウントダウンの前)に呼ぶ
