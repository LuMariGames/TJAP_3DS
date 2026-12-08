#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>

#include "vorbis.h"
#include "mp3.h"
#include "header.h"
#include "main.h"
#include "option.h"
#include "select.h"
#include "time.h"
#include "playback.h"

#include <opendsp.h>
#include <opendsp/audio.h>

int CHANNEL = 6;
bool stop = true;

extern float mix[12];

static opendspAudioStream* musicStream = NULL;
static bool dspReady = false;
static bool audioReady = false;
static bool waitingToPlay = false;
static bool* playFlag = NULL;

// --------------------------------------------------
// OpenDSP 初期化状態
// --------------------------------------------------

void playbackInit() {
	// audio.cpp 側でOpenDSPを初期化する。
	dspReady = true;
	audioReady = true;
}

// --------------------------------------------------
// 再生状態
// --------------------------------------------------

bool isPlaying(void) {
	if (musicStream == NULL) return false;

	opendspAudioState state = opendspAudioGetState(musicStream);

	return state == OPENDSP_AUDIO_PLAYING ||
		   state == OPENDSP_AUDIO_BUFFERING ||
		   state == OPENDSP_AUDIO_DRAINING;
}

// --------------------------------------------------
// 一時停止・再開
// --------------------------------------------------

bool togglePlayback(void) {
	if (musicStream == NULL) return false;

	opendspAudioState state = opendspAudioGetState(musicStream);

	if (state == OPENDSP_AUDIO_PAUSED) {
		opendspAudioResume(musicStream);
		return true;
	}

	if (state == OPENDSP_AUDIO_PLAYING || state == OPENDSP_AUDIO_BUFFERING){
		opendspAudioPause(musicStream);
		return false;
	}

	return false;
}

// --------------------------------------------------
// 停止
// --------------------------------------------------

void stopPlayback(void) {
	stop = true;
	waitingToPlay = false;

	if (musicStream != NULL) {
		opendspAudioStop(musicStream);
	}
}

// --------------------------------------------------
// ファイル形式判定
// --------------------------------------------------

int getFileType(const char* file) {
	FILE* ftest = fopen(file, "rb");

	if (ftest == NULL) return -1;
	uint32_t fileSig = 0;

	if (fread(&fileSig, 4, 1, ftest) == 0) {
		fclose(ftest);
		return FILE_TYPE_ERROR;
	}

	fclose(ftest);

	switch (fileSig) {
		// RIFF / WAV
		case 0x46464952:
			return FILE_TYPE_WAV;

		// FLAC
		case 0x43614c66:
			return FILE_TYPE_FLAC;

		// OGG
		case 0x5367674F:
			if (isVorbis(file) == 0)
				return FILE_TYPE_VORBIS;

			return FILE_TYPE_OPUS;

		default:
			// MP3
			if ((fileSig << 16) == 0xFBFF0000 ||
				(fileSig << 16) == 0xFAFF0000 ||
				(fileSig << 8) == 0x33444900)
			{
				return FILE_TYPE_MP3;
			}

			break;
	}

	return FILE_TYPE_ERROR;
}

// --------------------------------------------------
// ストリーム解放
// --------------------------------------------------

static bool closeMusicStream() {
	if (musicStream == NULL) return true;

	Result result = opendspAudioClose(&musicStream);

	if (R_SUCCEEDED(result)) {
		CHANNEL = 6;
		stop = true;
		waitingToPlay = false;
		return true;
	}

	return false;
}

// --------------------------------------------------
// 音楽ファイル再生
// --------------------------------------------------

void playFile(void* infoIn) {
	playbackInfo_t* info = (playbackInfo_t*)infoIn;

	if (info == NULL || info->file == NULL) return;

	changeFile(info->file, info, info->isPlay);
}

// --------------------------------------------------
// 再生ファイル変更
// --------------------------------------------------

int changeFile(const char* ep_file,struct playbackInfo_t* playbackInfo,bool* p_isPlayMain) {
	if (ep_file != NULL) {
		if (getFileType(ep_file) == FILE_TYPE_ERROR) return -1;
	}

	// 前のストリームを解放
	if (!closeMusicStream())
		return -1;

	if (ep_file == NULL || playbackInfo == NULL)
		return 0;

	if (!dspReady || !audioReady)
		return -1;

	// ファイルパスを保存
	playbackInfo->file = strdup(ep_file);
	if (playbackInfo->file == NULL) return -1;
	playbackInfo->isPlay = p_isPlayMain;
	playFlag = p_isPlayMain;
	stop = false;
	waitingToPlay = true;

	// OpenDSPのストリームを開く
	Result result = opendspAudioOpen(&musicStream,ep_file,NULL);

	if (R_FAILED(result)) {
		free(playbackInfo->file);
		playbackInfo->file = NULL;

		stop = true;
		waitingToPlay = false;

		return -1;
	}

	// 使用チャンネルを取得
	CHANNEL = opendspAudioGetChannel(musicStream);

	// 再生速度
	opendspAudioInfo audioInfo = {};
	audioInfo.struct_size = sizeof(audioInfo);

	if (R_SUCCEEDED(opendspAudioGetInfo(musicStream, &audioInfo))) {
		opendspAudioSetRate(musicStream,(float)audioInfo.sample_rate * mspeed());

		// 既存の再生位置設定を引き継ぐ
		double seekTime = starttime();

		if (seekTime > 0.0) {
			u64 frame = (u64)(seekTime * audioInfo.sample_rate);

			opendspAudioSeek(musicStream, frame);
		}
	}

	// ミキシング設定
	opendspAudioSetMix(musicStream, mix);

	// 補間設定
	ndspChnSetInterp(CHANNEL,NDSP_INTERP_LINEAR);

	// 再生開始
	// 実際の開始はplayFlagがtrueになってから
	return 0;
}

// --------------------------------------------------
// メイン画面の音楽
// --------------------------------------------------

void play_main_music(bool* p_isPlayMain, LIST_T Song) {
	char abs_path[512];

	snprintf(abs_path,sizeof(abs_path),"%s/%s",Song.path,Song.wave);
	changeFile(abs_path,&playbackInfo,p_isPlayMain);
}

// --------------------------------------------------
// 指定パスの音楽
// --------------------------------------------------

void path_play_main_music(bool* p_isPlayMain,char abs_path[512]) {
	stopPlayback();
	changeFile(abs_path,&playbackInfo,p_isPlayMain);
}

// --------------------------------------------------
// 一時停止
// --------------------------------------------------

void pasue_main_music(){
	if (isPlaying()) {
		togglePlayback();
	}
}

// --------------------------------------------------
// 停止
// --------------------------------------------------

void stop_main_music() {
	stopPlayback();

	closeMusicStream();

	if (playbackInfo.file != NULL) {
		free(playbackInfo.file);
		playbackInfo.file = NULL;
	}
}

// --------------------------------------------------
// 初期化
// --------------------------------------------------

struct playbackInfo_t playbackInfo;

void init_main_music() {
	playbackInfo.file = NULL;
	playbackInfo.isPlay = NULL;

	musicStream = NULL;

	stop = true;
	waitingToPlay = false;
}

// --------------------------------------------------
// メインループから呼び出す処理
// --------------------------------------------------

void updatePlayback() {
	if (musicStream == NULL)
		return;

	// 再生開始待ち
	if (waitingToPlay) {
		if (playFlag != NULL && *playFlag) {
			opendspAudioPlay(musicStream);

			waitingToPlay = false;
		}
	}

	// HOMEメニューなどに移動した場合
	if (!aptIsActive() && !get_isPause()) {
		if (opendspAudioGetState(musicStream)==OPENDSP_AUDIO_PLAYING) {
			opendspAudioPause(musicStream);
		}
	}

	// アプリ終了
	if (aptShouldClose()) {
		opendspAudioPause(musicStream);
	}
}

// --------------------------------------------------
// 音楽ファイル確認
// --------------------------------------------------

int check_wave(LIST_T Song) {
	char abs_path[512];

	snprintf(abs_path,sizeof(abs_path),"%s/%s",Song.path,Song.wave);
	int result = getFileType(abs_path);

	if (result == -1) return WARNING_WAVE_NO_EXIST;

	if (result != FILE_TYPE_VORBIS&&result != FILE_TYPE_MP3) {
		return WARNING_WAVE_NOT_OGG;
	}

	return -1;
}
