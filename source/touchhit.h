#pragma once
// タッチで太鼓を叩いた時の判定。
// 3DS の下画面は1点しか返さず、2か所に触れるとその間(だいたい真ん中)の点が返る。そこで、
//  - 触れたまま位置が大きく飛んだら「もう1本が触れた」とみなし、1本目 A と返ってきた点 M から、2本目の位置 B を推定する(B = A + (M - A) / TOUCH_MID)
//  - 2本とも触れている所からの大きな飛びは「どちらかが離れた」だけなので、叩いたとは数えない
// 1フレームに1回では、離れるのと触れるのが重なって見分けにくいので、本体が記録した細かい値(約 4ms ごと)を順に渡す。
#include <math.h>

#define TOUCH_MID     0.52f	// 間の点が、1本目から見て2本目までのどこに来るか(実機で 0.52 前後、ばらつき 0.04)
#define TOUCH_NEAR    45	// 推定した位置のこの範囲に、最近1本で叩いた位置があれば、その中間に寄せる(px)
#define TOUCH_KNOWN   12	// 覚えている位置と同じとみなす範囲(px)
#define TOUCH_MEM     10	// 覚えておく位置の数
#define TOUCH_JUMP    30	// これ以上飛んだら、指が増えたか減ったとみなす(px)
#define TOUCH_LAG     4		// 何回前の位置と比べるか(ゆっくり移る途中でも気づけるように)
#define TOUCH_SETTLE  8		// 飛んだ後のこの回数は、同じ向きに動き続けても位置が落ち着く途中とみなす
#define TOUCH_OUTSIDE 60	// 推定した位置が画面の外へこれ以上出たら、2本ではなく持ち替えとみなす(px)

struct TouchSample { bool held; float x, y; };
struct TouchHit { float x, y; };

struct TouchTrack {
	int n = 0;				// 触れている本数の推定(0〜2)
	float ax = 0, ay = 0;	// 1本目の位置(2本の時だけ使う)
	float hx[TOUCH_LAG], hy[TOUCH_LAG];	// 最近の位置([0] が一番古い)
	float vx = 0, vy = 0;	// 最後に飛んだ向き
	float cx = 0, cy = 0;	// 飛んだ先(落ち着くのを待っている)
	float fx = 0, fy = 0;	// 飛んだ直後の最初の位置
	int wait = 0;			// 飛んだ先が落ち着くのを待った回数
	int since = 99, lost = 99;	// 最後に飛んでから、離れてからの回数
	bool two = false;		// 離れる直前に2本触れていた
	bool unsure = false;	// 2本触れているのか、1本目がもう離れたのか決められない
	bool sure = true;		// 1本の時、今の位置が推定ではなく確かなもの
	float qx[TOUCH_MEM], qy[TOUCH_MEM];		// 1本だけで触れていた最近の位置(推定ではない正しい位置)。同じあたりを続けて叩くので、推定の補正に使う
	int qn = 0;
	bool fresh = false;		// 触れたばかりで、まだ hit として返していない

	static float len(float x, float y) { return sqrtf(x * x + y * y); }
	void fill(float x, float y) { for (int i = 0; i < TOUCH_LAG; i++) { hx[i] = x; hy[i] = y; } }
	void push(float x, float y) { for (int i = 1; i < TOUCH_LAG; i++) { hx[i - 1] = hx[i]; hy[i - 1] = hy[i]; } hx[TOUCH_LAG - 1] = x; hy[TOUCH_LAG - 1] = y; }

	void remember(float x, float y) { if (sure) { qx[qn % TOUCH_MEM] = x; qy[qn % TOUCH_MEM] = y; qn++; } }
	// (x,y) に一番近い、覚えている位置までの距離。(ox,oy) の近く(1本目自身)は除く
	float nearest(float x, float y, float ox, float oy, float skip, float* nx, float* ny) const {
		float best = 1e9f;
		for (int i = 0; i < qn && i < TOUCH_MEM; i++) {
			float d = len(x - qx[i], y - qy[i]);
			if (d < best && len(qx[i] - ox, qy[i] - oy) >= skip) { best = d; *nx = qx[i]; *ny = qy[i]; }
		}
		return best;
	}
	bool known(float x, float y) const { float a, b; return nearest(x, y, x, y, 0, &a, &b) < TOUCH_KNOWN; }

	// 叩いていない扱いで、今触れている所から始める(画面が切り替わった時など)
	void reset(bool held, float x, float y) {
		n = held ? 1 : 0;
		fill(x, y);
		vx = vy = 0; wait = 0; since = lost = 99;
		two = unsure = fresh = false; sure = true;
	}

	// 記録 num 個を進めて、叩いた位置を out(4 個まで)に入れ、数を返す。second = 2打目を数えるか
	int feed(const TouchSample* s, int num, bool second, TouchHit* out) {
		int cnt = 0;
		for (int i = 0; i < num; i++) step(s[i], second, out, &cnt);
		if (fresh) { fresh = false; add(out, &cnt, hx[TOUCH_LAG - 1], hy[TOUCH_LAG - 1]); }	// 触れた時は待たずに返す
		return cnt;
	}

private:
	static void add(TouchHit* out, int* cnt, float x, float y) {
		if (*cnt >= 4) return;
		out[*cnt].x = x < 0 ? 0 : x > 319 ? 319 : x;
		out[(*cnt)++].y = y < 0 ? 0 : y > 239 ? 239 : y;
	}

	void step(const TouchSample& s, bool second, TouchHit* out, int* cnt) {
		if (!s.held) {
			if (fresh) { fresh = false; add(out, cnt, hx[TOUCH_LAG - 1], hy[TOUCH_LAG - 1]); }
			if (n) { if (n == 1) remember(hx[0], hy[0]); two = n == 2; n = 0; lost = 0; wait = 0; }
			if (lost < 99) lost++;
			return;
		}
		float x = s.x, y = s.y;
		if (since < 99) since++;
		if (n == 0) {
			// 一瞬だけ途切れたもの: 2本のうち1本が離れる時と、同じ場所のまま
			bool chatter = (two && lost <= 3) || (lost <= 2 && len(x - hx[TOUCH_LAG - 1], y - hy[TOUCH_LAG - 1]) < TOUCH_JUMP);
			n = 1; sure = true; two = unsure = false; lost = since = 99; wait = 0;
			fill(x, y);
			fresh = !chatter;
			return;
		}
		if (!second) { fill(x, y); return; }
		if (fresh) {
			if (len(x - hx[TOUCH_LAG - 1], y - hy[TOUCH_LAG - 1]) < TOUCH_JUMP) { fill(x, y); return; }	// 触れた直後の値は安定しないので、新しい方を使う
			fresh = false;		// 触れてすぐに、もう1本が触れた
			add(out, cnt, hx[TOUCH_LAG - 1], hy[TOUCH_LAG - 1]);
		}
		float ox = hx[0], oy = hy[0];
		if (wait == 0) {
			if (len(x - ox, y - oy) < TOUCH_JUMP) { push(x, y); return; }
			wait = 1; cx = fx = x; cy = fy = y;
			return;
		}
		if (len(x - ox, y - oy) < TOUCH_JUMP) { wait = 0; push(x, y); return; }	// 一瞬だけの乱れだった
		if (len(x - cx, y - cy) >= 10 && wait < 3) { wait++; cx = x; cy = y; return; }	// まだ動いている
		wait = 0;
		jump(hx[TOUCH_LAG - 1], hy[TOUCH_LAG - 1], x, y, out, cnt);
	}

	// 位置が (ox,oy) から (x,y) へ飛んだ
	void jump(float ox, float oy, float x, float y, TouchHit* out, int* cnt) {
		float dx = x - ox, dy = y - oy;
		bool same = dx * vx + dy * vy > 0;
		fill(x, y);
		if (since <= TOUCH_SETTLE && same) {	// 位置が落ち着く途中か、2打目のすぐ後に1本目が離れた
			since = 0;
			if (n == 2) {
				if (known(x, y)) { n = 1; unsure = false; }	// 覚えている位置に来たので、残った1本の位置
				else unsure = true;
			}
			return;
		}
		vx = dx; vy = dy; since = 0;
		if (n == 2) {
			bool back = dx * (ax - ox) + dy * (ay - oy) > 0;
			if (!(unsure && back && len(x - ax, y - ay) > 0.35f * len(ox - ax, oy - ay))) {	// どちらかが離れた。残った方の位置がそのまま返る
				n = 1; sure = true; unsure = false;
				return;
			}
			// 1本目はもう離れていて、新しく1本触れた
		}
		else remember(ox, oy);
		unsure = false;
		float ex = ox + dx / TOUCH_MID, ey = oy + dy / TOUCH_MID, nx = 0, ny = 0;
		if (len(fx - x, fy - y) >= 20) {	// 間の点を通ってすぐに1本目が離れた: 今の位置がそのまま2本目(覚えている位置に、推定より近い時だけ)
			float k = ((fx - ox) * dx + (fy - oy) * dy) / (dx * dx + dy * dy);
			if (k > 0.3f && k < 0.72f && nearest(x, y, ox, oy, TOUCH_JUMP, &nx, &ny) < nearest(ex, ey, ox, oy, TOUCH_JUMP, &nx, &ny)) {
				n = 1; sure = true;
				add(out, cnt, x, y);
				return;
			}
		}
		if (nearest(ex, ey, ox, oy, TOUCH_JUMP, &nx, &ny) < TOUCH_NEAR) { ex = (ex + nx) / 2; ey = (ey + ny) / 2; }
		else if (known(x, y) || ex < -TOUCH_OUTSIDE || ex > 319 + TOUCH_OUTSIDE || ey < -TOUCH_OUTSIDE || ey > 239 + TOUCH_OUTSIDE) {	// 1本目が離れるのと同時に2本目が触れた
			n = 1; sure = false;
			add(out, cnt, x, y);
			return;
		}
		n = 2;
		ax = ox; ay = oy;
		add(out, cnt, ex, ey);
	}
};
