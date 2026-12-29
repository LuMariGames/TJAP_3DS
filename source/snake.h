#pragma once
#include <3ds.h>

// 隠しミニゲーム「連打ヘビ」(選曲画面でコナミコマンド)
void snake_start();
void snake_wait();	// ホーム画面などから戻った時。次に向きを変えるまで止めておく
// 入力を処理する。選曲画面に戻る時は true
bool snake_update(u32 kDown, u32 kHeld, const touchPosition& tp);
void snake_draw_top();
void snake_draw_bottom();
