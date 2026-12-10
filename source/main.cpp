#include <stdio.h>
#include <stdlib.h>

#include "header.h"
#include "time.h"
#include "notes.h"
#include "tja.h"
#include "audio.h"
#include "playback.h"
#include "score.h"
#include "select.h"
#include "option.h"
#include "skin.h"
#include "result.h"
#include "main.h"
#include "mp3.h"
#include "vorbis.h"
#include "spng.h"

extern int course,courselife,TotalBadCount,combo,loadend;
extern float NowBPM;
extern bool isGOGO;
typedef struct {
	int32_t count;
	uint8_t don;
	uint8_t katsu;
	uint8_t px;
	uint8_t py;
} ghostdata;

C2D_Sprite sprites[SPRITES_NUMER];	//画像用
static C2D_SpriteSheet spriteSheet,otherspsh,dancerspsh;
C2D_TextBuf g_dynamicBuf;
C2D_Text dynText;
Thread chartload;
bool isPause = false,isNotesStart = false,isMusicStart = false,isPlayMain = false,isExit = false,isAniBg = false;
char buffer[BUFFER_SIZE];
int scene_state = SCENE_SELECTLOAD,bgcnt = -1,cnt = 0,playcnt = 0,TotalFailedCount,dcd,dn_x,dn_y,dg_x,dg_y;
bool dance = false,plusimg_player = false;	//拡張スキン用
unsigned int dancnt = 0;		//拡張スキン用
ghostdata read_data,write_data[81920];

void draw_debug(float x,float y,const char *text){

	//使用例
	//snprintf(get_buffer(),BUFFER_SIZE,"%d",10);
	//draw_debug(300,0,get_buffer());

	C2D_TextBufClear(g_dynamicBuf);
	C2D_TextParse(&dynText,g_dynamicBuf,text);
	C2D_TextOptimize(&dynText);
	C2D_DrawText(&dynText,C2D_WithColor,x,y,0.5f,0.5f,0.5f,C2D_Color32f(0.0f,1.0f,0.0f,1.0f));
}

void init_main(){

	romfsInit();
	gfxInit(GSP_BGR8_OES,GSP_BGR8_OES,false);
	C3D_Init(C3D_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();
	g_dynamicBuf = C2D_TextBufNew(4096);
	osSetSpeedupEnable(true);
}

void exit_main(){

	C2D_TextBufDelete(g_dynamicBuf);

	fontfree();
	C2D_Fini();
	C3D_Fini();
	exit_music();
	exit_option();
	exit_skin();
	gfxExit();
	romfsExit();
}

inline void button_game(int *isDon,int *isKatsu,OPTION_T Option,unsigned int key){

	int numKeys = 20;

	int Optionkeys[] = {
		Option.KEY_A,Option.KEY_B,Option.KEY_X,Option.KEY_Y,Option.KEY_R,Option.KEY_ZR,Option.KEY_L,Option.KEY_ZL,Option.KEY_DUP,Option.KEY_DDOWN,Option.KEY_DRIGHT,Option.KEY_DLEFT,
		Option.KEY_CPAD_UP,Option.KEY_CPAD_DOWN,Option.KEY_CPAD_RIGHT,Option.KEY_CPAD_LEFT,Option.KEY_CSTICK_UP,Option.KEY_CSTICK_DOWN,Option.KEY_CSTICK_RIGHT,Option.KEY_CSTICK_LEFT };
	unsigned int keys[] = {
		KEY_A,KEY_B,KEY_X,KEY_Y,KEY_R,KEY_ZR,KEY_L,KEY_ZL,KEY_DUP,KEY_DDOWN,KEY_DRIGHT,KEY_DLEFT,
		KEY_CPAD_UP,KEY_CPAD_DOWN,KEY_CPAD_RIGHT,KEY_CPAD_LEFT,KEY_CSTICK_UP,KEY_CSTICK_DOWN,KEY_CSTICK_RIGHT,KEY_CSTICK_LEFT};

	for (int i = 0; i<numKeys;++i){
		if (key&keys[i]){
			if (Optionkeys[i] == KEY_DON)++(*isDon);
			else if (Optionkeys[i] == KEY_KATSU)++(*isKatsu);
		}
	}
}

bool check_dsp1(){ //DSP1を起動しているか確認

	FILE* fp = fopen(PATH_DSP1,"r");

	if (fp == NULL)return false;
	fclose(fp);

	return true;
}

double DonMeasure = 0.0;

inline int time_count() {
	u8 tc;
	if(plusimg_player&&isGOGO)tc=((int)floor(DonMeasure*24)%12);
	else {
		return(int)floor(DonMeasure*(8-(isGOGO*4)))%2+(isGOGO*2);
	}
	switch(tc){
	case 0:return 0+(isGOGO*2);
	case 1:return 0+(isGOGO*2);
	case 2:return 0+(isGOGO*2);
	case 3:return 0+(isGOGO*2);
	case 4:return 1+(isGOGO*2);
	case 5:return 2+(isGOGO*2);
	case 6:return 3+(isGOGO*2);
	case 7:return 3+(isGOGO*2);
	case 8:return 3+(isGOGO*2);
	case 9:return 3+(isGOGO*2);
	case 10:return 2+(isGOGO*2);
	case 11:return 1+(isGOGO*2);
	default:return 0;
	}
}

inline int dancer_time_count(int NUM) {
	return(int)floor(DonMeasure*0.25*NUM)%NUM;
}

u32 GetNextPowerOf2(u32 v) {
	v--;
	v |= v >> 1;
	v |= v >> 2;
	v |= v >> 4;
	v |= v >> 8;
	v |= v >> 16;
	v++;
	return (v >= 64 ? v : 64);
}

bool loadPNGAsC2DImage(C2D_Image *texture, const char* filename, bool rgba, unsigned int width, unsigned int height, float img_x, float img_y) {
	// 1. ファイルオープン
	FILE *f = fopen(filename, "rb");
	if (!f) return false;

	// 2. spng コンテキストの作成
	spng_ctx *ctx = spng_ctx_new(0);
	if (!ctx) {
		fclose(f);
		return false;
	}

	spng_set_png_file(ctx, f);

	// 3. PNGヘッダー情報の取得 (幅・高さ)
	struct spng_ihdr ihdr;
	if (spng_get_ihdr(ctx, &ihdr) != 0) {
		spng_ctx_free(ctx);
		fclose(f);
		return false;
	}

	u32 w = ihdr.width;
	u32 h = ihdr.height;

	// 4. フォーマット設定およびバッファサイズ計算
	int fmt = rgba ? SPNG_FMT_RGBA8 : SPNG_FMT_RGB8;
	size_t image_size = 0;
	if (spng_decoded_image_size(ctx, fmt, &image_size) != 0) {
		spng_ctx_free(ctx);
		fclose(f);
		return false;
	}

	// 5. デコード用メモリの確保と実行
	unsigned char* image = (unsigned char*)malloc(image_size);
	if (!image) {
		spng_ctx_free(ctx);
		fclose(f);
		return false;
	}

	if (spng_decode_image(ctx, image, image_size, fmt, SPNG_DECODE_TRNS) != 0) {
		free(image);
		spng_ctx_free(ctx);
		fclose(f);
		return false;
	}

	// spngのリソースとファイルハンドルを解放
	spng_ctx_free(ctx);
	fclose(f);

	// 6. C3D テクスチャ構造体の確保
	C3D_Tex *tex = new C3D_Tex;
	Tex3DS_SubTexture *subtex = new Tex3DS_SubTexture;

	u32 w_pow2 = GetNextPowerOf2(w);
	u32 h_pow2 = GetNextPowerOf2(h);

	if (rgba) {
		C3D_TexInit(tex, w_pow2, h_pow2, GPU_RGBA8);
		memset(tex->data, 0, tex->size);
		
		for (u32 y = 0; y < h; y++) {
			for (u32 x = 0; x < w; x++) {
				u32 dst_pos = ((((y >> 3) * (w_pow2 >> 3) + (x >> 3)) << 6) + ((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3))) * 4;
				u32 src_pos = (y * w + x) * 4;
				
				u8 r = image[src_pos + 0];
				u8 g = image[src_pos + 1];
				u8 b = image[src_pos + 2];
				u8 a = image[src_pos + 3];

				((u8*)tex->data)[dst_pos + 0] = a;
				((u8*)tex->data)[dst_pos + 1] = b;
				((u8*)tex->data)[dst_pos + 2] = g;
				((u8*)tex->data)[dst_pos + 3] = r;
			}
		}
	}
	else {
		C3D_TexInit(tex, w_pow2, h_pow2, GPU_RGB8);
		memset(tex->data, 0, tex->size);

		for (u32 y = 0; y < h; y++) {
			for (u32 x = 0; x < w; x++) {
				u32 dst_pos = ((((y >> 3) * (w_pow2 >> 3) + (x >> 3)) << 6) + ((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3))) * 3;
				u32 src_pos = (y * w + x) * 3;
				
				u8 r = image[src_pos + 0];
				u8 g = image[src_pos + 1];
				u8 b = image[src_pos + 2];
				
				((u8*)tex->data)[dst_pos + 0] = b;
				((u8*)tex->data)[dst_pos + 1] = g;
				((u8*)tex->data)[dst_pos + 2] = r;
			}
		}
	}
		
	subtex->width = width;
	subtex->height = height;
	subtex->left = ((float)img_x / (float)w_pow2);
	subtex->top = 1.f - ((float)img_y / (float)h_pow2);
	subtex->right = (float)(subtex->width + img_x) / (float)w_pow2;
	subtex->bottom = 1.f - ((float)(subtex->height + img_y) / (float)h_pow2);

	C3D_TexFlush(tex);
	tex->border = 0x00000000;
	C3D_TexSetWrap(tex, GPU_CLAMP_TO_BORDER, GPU_CLAMP_TO_BORDER);
	free(image);

	if (subtex->left < 1.0f && subtex->top > 0.0f) {
		texture->tex = tex;
		texture->subtex = subtex;
		return true;
	}

	// 条件を満たさない場合はメモリを破棄して失敗を返す
	delete tex;
	delete subtex;
	return false;
}

inline static void load_sprites(){

	if (exist_file("sdmc:/tjafiles/theme/default.t3x"))spriteSheet = C2D_SpriteSheetLoad("sdmc:/tjafiles/theme/default.t3x");
	else spriteSheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
	otherspsh = C2D_SpriteSheetLoad("romfs:/gfx/other.t3x");
	if (exist_file("sdmc:/tjafiles/theme/dancer.t3x")){
		dancerspsh = C2D_SpriteSheetLoad("sdmc:/tjafiles/theme/dancer.t3x");
		dance = true;
		dancnt = (unsigned int)C2D_SpriteSheetCount(dancerspsh);
	}
	if (!spriteSheet)svcBreak(USERBREAK_PANIC);

	for (int i = 0,j = 91; i<j; ++i){
		C2D_SpriteFromSheet(&sprites[i],spriteSheet,i);
		C2D_SpriteSetCenter(&sprites[i],0.5f,0.5f);
	}
	C2D_SpriteSetCenter(&sprites[SPRITE_BALLOON],0.203125f,0.5f);
	C2D_SpriteSetCenterRaw(&sprites[SPRITE_BALLOON_1],9,12);
	C2D_SpriteSetCenterRaw(&sprites[SPRITE_BALLOON_2],9,26);
	C2D_SpriteSetCenterRaw(&sprites[SPRITE_BALLOON_3],9,31);
	C2D_SpriteSetCenterRaw(&sprites[SPRITE_BALLOON_4],9,45);
	C2D_SpriteSetCenterRaw(&sprites[SPRITE_BALLOON_5],9,51);
	C2D_SpriteSetCenterRaw(&sprites[SPRITE_BALLOON_6],9,59);
	C2D_SpriteScale(&sprites[SPRITE_LANE_EXPERT],NOTES_AREA/sprites[SPRITE_LANE_EXPERT].image.subtex->width,46.0/sprites[SPRITE_LANE_EXPERT].image.subtex->height);
	C2D_SpriteScale(&sprites[SPRITE_LANE_MASTER],NOTES_AREA/sprites[SPRITE_LANE_MASTER].image.subtex->width,46.0/sprites[SPRITE_LANE_MASTER].image.subtex->height);

	C2D_SpriteFromSheet(&sprites[SPRITE_TOUCH],otherspsh,0);
	C2D_SpriteSetCenter(&sprites[SPRITE_TOUCH],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_BOMB],otherspsh,1);
	C2D_SpriteSetCenter(&sprites[SPRITE_BOMB],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_POTATO],otherspsh,2);
	C2D_SpriteSetCenter(&sprites[SPRITE_POTATO],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_POTATO_1],otherspsh,3);
	C2D_SpriteSetCenter(&sprites[SPRITE_POTATO_1],0.5f,0.0f);
	C2D_SpriteFromSheet(&sprites[SPRITE_POTATO_2],otherspsh,4);
	C2D_SpriteSetCenter(&sprites[SPRITE_POTATO_2],0.5f,0.0f);
	C2D_SpriteFromSheet(&sprites[SPRITE_DENDEN],otherspsh,5);
	C2D_SpriteSetCenter(&sprites[SPRITE_DENDEN],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_RAINBOW],otherspsh,6);
	C2D_SpriteSetCenter(&sprites[SPRITE_RAINBOW],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_TIMEBOMB],otherspsh,7);
	C2D_SpriteSetCenter(&sprites[SPRITE_TIMEBOMB],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_BACKGROUND],otherspsh,8);
	C2D_SpriteSetCenter(&sprites[SPRITE_BACKGROUND],0.5f,0.5f);
	C2D_SpriteSetPos(&sprites[SPRITE_BACKGROUND],TOP_WIDTH * 0.5,192);
	C2D_SpriteFromSheet(&sprites[SPRITE_BOTTOM_2],otherspsh,9);
	C2D_SpriteSetCenter(&sprites[SPRITE_BOTTOM_2],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_EMBLEM_ENDLESS],otherspsh,10);
	C2D_SpriteSetCenter(&sprites[SPRITE_EMBLEM_ENDLESS],0.5f,0.5f);
	C2D_SpriteFromSheet(&sprites[SPRITE_PURPLE],otherspsh,11);
	C2D_SpriteSetCenter(&sprites[SPRITE_PURPLE],0.5f,0.5f);

	if(exist_file("sdmc:/tjafiles/theme/def/notes.png")){
		loadPNGAsC2DImage(&sprites[SPRITE_DON].image,"sdmc:/tjafiles/theme/def/notes.png",true,32,32,0,0);
		sprites[SPRITE_DON].params.pos.w = 32; sprites[SPRITE_DON].params.pos.h = 32;
		C2D_SpriteSetCenter(&sprites[SPRITE_DON],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_KATSU].image,"sdmc:/tjafiles/theme/def/notes.png",true,32,32,32,0);
		C3D_TexDelete(sprites[SPRITE_KATSU].image.tex);
		sprites[SPRITE_KATSU].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_KATSU].params.pos.w = 32; sprites[SPRITE_KATSU].params.pos.h = 32;
		C2D_SpriteSetCenter(&sprites[SPRITE_KATSU],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_ROLL_START].image,"sdmc:/tjafiles/theme/def/notes.png",true,32,32,64,0);
		C3D_TexDelete(sprites[SPRITE_ROLL_START].image.tex);
		sprites[SPRITE_ROLL_START].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_ROLL_START].params.pos.w = 32; sprites[SPRITE_ROLL_START].params.pos.h = 32;
		C2D_SpriteSetCenter(&sprites[SPRITE_ROLL_START],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_BALLOON].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,32,0,32);
		C3D_TexDelete(sprites[SPRITE_BALLOON].image.tex);
		sprites[SPRITE_BALLOON].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_BALLOON].params.pos.w = 64; sprites[SPRITE_BALLOON].params.pos.h = 32;
		C2D_SpriteSetCenter(&sprites[SPRITE_BALLOON],0.203125f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_ROLL_INT].image,"sdmc:/tjafiles/theme/def/notes.png",true,16,32,72,32);
		C3D_TexDelete(sprites[SPRITE_ROLL_INT].image.tex);
		sprites[SPRITE_ROLL_INT].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_ROLL_INT].params.pos.w = 16; sprites[SPRITE_ROLL_INT].params.pos.h = 32;
		C2D_SpriteSetCenter(&sprites[SPRITE_ROLL_INT],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_ROLL_END].image,"sdmc:/tjafiles/theme/def/notes.png",true,32,32,128,0);
		C3D_TexDelete(sprites[SPRITE_ROLL_END].image.tex);
		sprites[SPRITE_ROLL_END].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_ROLL_END].params.pos.w = 32; sprites[SPRITE_ROLL_END].params.pos.h = 32;
		C2D_SpriteSetCenter(&sprites[SPRITE_ROLL_END],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_BIG_ROLL_INT].image,"sdmc:/tjafiles/theme/def/notes.png",true,16,64,104,0);
		C3D_TexDelete(sprites[SPRITE_BIG_ROLL_INT].image.tex);
		sprites[SPRITE_BIG_ROLL_INT].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_BIG_ROLL_INT].params.pos.w = 16; sprites[SPRITE_BIG_ROLL_INT].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_BIG_ROLL_INT],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_BIG_DON].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,192,0);
		C3D_TexDelete(sprites[SPRITE_BIG_DON].image.tex);
		sprites[SPRITE_BIG_DON].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_BIG_DON].params.pos.w = 64; sprites[SPRITE_BIG_DON].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_BIG_DON],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_BIG_KATSU].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,128,64);
		C3D_TexDelete(sprites[SPRITE_BIG_KATSU].image.tex);
		sprites[SPRITE_BIG_KATSU].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_BIG_KATSU].params.pos.w = 64; sprites[SPRITE_BIG_KATSU].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_BIG_KATSU],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_BIG_ROLL_START].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,192,64);
		C3D_TexDelete(sprites[SPRITE_BIG_ROLL_START].image.tex);
		sprites[SPRITE_BIG_ROLL_START].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_BIG_ROLL_START].params.pos.w = 64; sprites[SPRITE_BIG_ROLL_START].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_BIG_ROLL_START],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_BIG_ROLL_END].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,64,64);
		C3D_TexDelete(sprites[SPRITE_BIG_ROLL_END].image.tex);
		sprites[SPRITE_BIG_ROLL_END].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_BIG_ROLL_END].params.pos.w = 64; sprites[SPRITE_BIG_ROLL_END].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_BIG_ROLL_END],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_BOMB].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,0,64);
		C3D_TexDelete(sprites[SPRITE_BOMB].image.tex);
		sprites[SPRITE_BOMB].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_BOMB].params.pos.w = 64; sprites[SPRITE_BOMB].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_BOMB],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_POTATO].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,0,128);
		C3D_TexDelete(sprites[SPRITE_POTATO].image.tex);
		sprites[SPRITE_POTATO].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_POTATO].params.pos.w = 64; sprites[SPRITE_POTATO].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_POTATO],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_TIMEBOMB].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,64,128);
		C3D_TexDelete(sprites[SPRITE_TIMEBOMB].image.tex);
		sprites[SPRITE_TIMEBOMB].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_TIMEBOMB].params.pos.w = 64; sprites[SPRITE_TIMEBOMB].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_TIMEBOMB],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_DENDEN].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,128,192,128);
		C3D_TexDelete(sprites[SPRITE_DENDEN].image.tex);
		sprites[SPRITE_DENDEN].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_DENDEN].params.pos.w = 64; sprites[SPRITE_DENDEN].params.pos.h = 128;
		C2D_SpriteSetCenter(&sprites[SPRITE_DENDEN],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_PURPLE].image,"sdmc:/tjafiles/theme/def/notes.png",true,64,64,128,128);
		C3D_TexDelete(sprites[SPRITE_PURPLE].image.tex);
		sprites[SPRITE_PURPLE].image.tex=sprites[SPRITE_DON].image.tex;
		sprites[SPRITE_PURPLE].params.pos.w = 64; sprites[SPRITE_PURPLE].params.pos.h = 64;
		C2D_SpriteSetCenter(&sprites[SPRITE_PURPLE],0.5f,0.5f);
	}
	if(exist_file("sdmc:/tjafiles/theme/def/donchan.png")){
		loadPNGAsC2DImage(&sprites[SPRITE_DONCHAN_0].image,"sdmc:/tjafiles/theme/def/donchan.png",true,256,128,0,0);
		sprites[SPRITE_DONCHAN_0].params.pos.w = 256; sprites[SPRITE_DONCHAN_0].params.pos.h = 128;
		C2D_SpriteSetCenter(&sprites[SPRITE_DONCHAN_0],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_DONCHAN_1].image,"sdmc:/tjafiles/theme/def/donchan.png",true,256,128,256,0);
		C3D_TexDelete(sprites[SPRITE_DONCHAN_1].image.tex);
		sprites[SPRITE_DONCHAN_1].image.tex=sprites[SPRITE_DONCHAN_0].image.tex;
		sprites[SPRITE_DONCHAN_1].params.pos.w = 256; sprites[SPRITE_DONCHAN_1].params.pos.h = 128;
		C2D_SpriteSetCenter(&sprites[SPRITE_DONCHAN_1],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_DONCHAN_2].image,"sdmc:/tjafiles/theme/def/donchan.png",true,256,128,0,128);
		C3D_TexDelete(sprites[SPRITE_DONCHAN_2].image.tex);
		sprites[SPRITE_DONCHAN_2].image.tex=sprites[SPRITE_DONCHAN_0].image.tex;
		sprites[SPRITE_DONCHAN_2].params.pos.w = 256; sprites[SPRITE_DONCHAN_2].params.pos.h = 128;
		C2D_SpriteSetCenter(&sprites[SPRITE_DONCHAN_2],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_DONCHAN_3].image,"sdmc:/tjafiles/theme/def/donchan.png",true,256,128,256,128);
		C3D_TexDelete(sprites[SPRITE_DONCHAN_3].image.tex);
		sprites[SPRITE_DONCHAN_3].image.tex=sprites[SPRITE_DONCHAN_0].image.tex;
		sprites[SPRITE_DONCHAN_3].params.pos.w = 256; sprites[SPRITE_DONCHAN_3].params.pos.h = 128;
		C2D_SpriteSetCenter(&sprites[SPRITE_DONCHAN_3],0.5f,0.5f);

		loadPNGAsC2DImage(&sprites[SPRITE_DONCHAN_4].image,"sdmc:/tjafiles/theme/def/donchan.png",true,256,128,512,128);
		plusimg_player = loadPNGAsC2DImage(&sprites[SPRITE_DONCHAN_5].image,"sdmc:/tjafiles/theme/def/donchan.png",true,256,128,768,128);
	}
	if(exist_file("sdmc:/tjafiles/theme/def/bg.png")){
		loadPNGAsC2DImage(&sprites[SPRITE_TOP_2].image,"sdmc:/tjafiles/theme/def/bg.png",false,400,86,0,0);
		sprites[SPRITE_TOP_2].params.pos.w = 400; sprites[SPRITE_TOP_2].params.pos.h = 86;
		C2D_SpriteSetCenter(&sprites[SPRITE_TOP_2],0.5f,0.5f);
		loadPNGAsC2DImage(&sprites[SPRITE_TOP_3].image,"sdmc:/tjafiles/theme/def/bg.png",false,400,96,0,144);
		C3D_TexDelete(sprites[SPRITE_TOP_3].image.tex);
		sprites[SPRITE_TOP_3].image.tex=sprites[SPRITE_TOP_2].image.tex;
		sprites[SPRITE_TOP_3].params.pos.w = 400; sprites[SPRITE_TOP_3].params.pos.h = 96;
		C2D_SpriteSetCenter(&sprites[SPRITE_TOP_3],0.5f,0.5f);
	}

	if (dance){
		for (int i = 0,j = dancnt; i<j; ++i){
			C2D_SpriteFromSheet(&sprites[SPRITE_DANCER_0+i],dancerspsh,i);
			C2D_SpriteSetCenter(&sprites[SPRITE_DANCER_0+i],0.5f,0.5f);
		}
	}

	for (int i = 0; i<20; ++i)C2D_SpriteSetCenter(&sprites[SPRITE_COMBO_0+i],0.5f,1.0f);
	for (int i = 0; i<4; ++i)C2D_SpriteSetPos(&sprites[SPRITE_EFFECT_PERFECT+i],NOTES_JUDGE_X,NOTES_JUDGE_Y);

	C2D_SpriteSetCenter(&sprites[SPRITE_EFFECT_GOGO],0.5-(17.0/90.0),0.5f);
	C2D_SpriteSetPos(&sprites[SPRITE_TOP],TOP_WIDTH * 0.5,TOP_HEIGHT * 0.5);
	C2D_SpriteSetPos(&sprites[SPRITE_TOP_2],TOP_WIDTH * 0.5,43);
	C2D_SpriteSetPos(&sprites[SPRITE_TOP_3],TOP_WIDTH * 0.5,192);
	C2D_SpriteSetPos(&sprites[SPRITE_BOTTOM],BOTTOM_WIDTH * 0.5,BOTTOM_HEIGHT * 0.5);
	C2D_SpriteSetPos(&sprites[SPRITE_BOTTOM_2],BOTTOM_WIDTH * 0.5,BOTTOM_HEIGHT * 0.5);
	C2D_SpriteSetPos(&sprites[SPRITE_DONCHAN_0],dn_x,dn_y);
	C2D_SpriteSetPos(&sprites[SPRITE_DONCHAN_1],dn_x,dn_y);
	C2D_SpriteSetPos(&sprites[SPRITE_DONCHAN_2],dg_x,dg_y);
	C2D_SpriteSetPos(&sprites[SPRITE_DONCHAN_3],dg_x,dg_y);
	if(plusimg_player){
		C3D_TexDelete(sprites[SPRITE_DONCHAN_4].image.tex);
		sprites[SPRITE_DONCHAN_4].image.tex=sprites[SPRITE_DONCHAN_0].image.tex;
		C3D_TexDelete(sprites[SPRITE_DONCHAN_5].image.tex);
		sprites[SPRITE_DONCHAN_5].image.tex=sprites[SPRITE_DONCHAN_0].image.tex;
		sprites[SPRITE_DONCHAN_4].params.pos.w = 256; sprites[SPRITE_DONCHAN_4].params.pos.h = 128;
		C2D_SpriteSetCenter(&sprites[SPRITE_DONCHAN_4],0.5f,0.5f);
		C2D_SpriteSetPos(&sprites[SPRITE_DONCHAN_4],dg_x,dg_y);
		sprites[SPRITE_DONCHAN_5].params.pos.w = 256; sprites[SPRITE_DONCHAN_5].params.pos.h = 128;
		C2D_SpriteSetCenter(&sprites[SPRITE_DONCHAN_5],0.5f,0.5f);
		C2D_SpriteSetPos(&sprites[SPRITE_DONCHAN_5],dg_x,dg_y);
	}
	for (int i = 0; i<7; ++i)C2D_SpriteSetPos(&sprites[SPRITE_EMBLEM_EASY+i],31,113);
	C2D_SpriteSetPos(&sprites[SPRITE_EMBLEM_ENDLESS],31,113);

	C3D_TexSetFilter(sprites[SPRITE_DON].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_KATSU].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_BIG_DON].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_BIG_KATSU].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_ROLL_START].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_BIG_ROLL_START].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_ROLL_END].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_BIG_ROLL_END].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_BALLOON].image.tex,GPU_LINEAR,GPU_LINEAR);
	C3D_TexSetFilter(sprites[SPRITE_BOMB].image.tex,GPU_LINEAR,GPU_LINEAR);
}

int touch_x,touch_y,touch_cnt,PreTouch_x,PreTouch_y,	//タッチ用
memtch_x,memtch_y;
LIST_T SelectedSong;

int main(){

	init_main();
	touchPosition tp;	//下画面タッチした座標

	C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP,GFX_LEFT);
	C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM,GFX_LEFT);

	TJA_HEADER_T TJA_Header;
	OPTION_T Option, befOption;
	SKIN_T Skin;

	int ComboCnt = 0,notes_cnt = 0,warning = -1,course = COURSE_ONI,tmp = 0,measure = 0,khdcnt = 0,
	mintime1=0,mintime2=0,mintime3=0,BeforeCombo=-1,don_cnt=0,katsu_cnt=0,tch_cnt=0,ghostnum=0;
	double FirstMeasureTime = INT_MAX,offset = 0,CurrentTimeMain = -1000;
	bool bottaikoview = false;
	FILE *fp_write;
	FILE *fp_read;

	load_option();
	get_option(&Option);
	load_skin();
	get_skin(&Skin);
	dn_x = Skin.don_x,dn_y = Skin.don_y,dg_x = Skin.don_gogo_x,dg_y = Skin.don_gogo_y;
	if (!Option.exse)load_sound();
	else if (Option.exse)sd_load_sound();
	load_sprites();
	chartload = threadCreate(load_file_main,(void*)(""),16384,0x3f,-2,true);

	while (aptMainLoop()){

		if (isExit)break;
		hidScanInput();
		hidTouchRead(&tp);
		unsigned int key = hidKeysDown(),keyhold = hidKeysHeld();
		int isDon = 0,isKatsu = 0;
		bool istjaloaded = false;
		get_option(&Option);

		//描画開始(値を「C3D_FRAME_SYNCDRAW」にしないとクラッシュ)
		if (loadend<3)aptSetHomeAllowed(false);
		else aptSetHomeAllowed(true);
		C3D_FrameBegin(!Option.dispFps);

		//上画面
		C2D_TargetClear(top,C2D_Color32(0x42,0x42,0x42,0xFF));
		C3D_FrameDrawOn(top);
		C2D_SceneTarget(top);

		switch (scene_state){
		case SCENE_SELECTLOAD:	//ロード画面

			aptSetSleepAllowed(false);
			if (loadend==0&&keyhold==(KEY_A|KEY_B|KEY_X|KEY_Y))isEx=true;
			snprintf(get_buffer(),BUFFER_SIZE,"TJAPlayer for 3DS v%s",VERSION);
			draw_select_text(120,70,get_buffer());
			draw_select_text(120,100,"Now Loading...");
			if (isEx)draw_select_text(0,200,"inner notechart mode!");
			if (loadend>0)draw_select_text(0,225,"SELECT to Skip ");

			if (tp.px != 0&&tp.py != 0){	//タッチ位置の取得

				PreTouch_x = touch_x,PreTouch_y = touch_y;
				touch_x = tp.px,touch_y = tp.py;

				if ((key&KEY_TOUCH || 
					pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)> 20.0)&&
					(touch_x-160)*(touch_x-160)+(touch_y-135)*(touch_y-135)<= 105 * 105&&touch_cnt<2){
					++isDon;
					tch_cnt = 6;
					memtch_x = touch_x,memtch_y = touch_y;
					++touch_cnt;
				}
				else if ((key&KEY_TOUCH ||
					pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)> 20.0)&&
					touch_cnt<2){
					++isKatsu;
					tch_cnt = 6;
					memtch_x = touch_x,memtch_y = touch_y;
					++touch_cnt;
				}
			}
			else {
				touch_x = 0,touch_y = 0,touch_cnt = 0,PreTouch_x = 0,PreTouch_y = 0;
			}
			button_game(&isDon,&isKatsu,Option,key);
			if (isKatsu>0){
				katsu_cnt = 30;
				don_cnt = 0;
				play_sound(SOUND_KATSU);		//カツ
			}
			else if (isDon>0){
				katsu_cnt = 0;
				don_cnt = 30;
				play_sound(SOUND_DON);		//ドン
			}

			//下画面
			if (katsu_cnt>0)C2D_TargetClear(bottom,C2D_Color32(0x73,0xF7,0xEF,0xFF));
			else C2D_TargetClear(bottom,C2D_Color32(0xFF,0xE7,0x8C,0xFF));
			C3D_FrameDrawOn(bottom);
			C2D_SceneTarget(bottom);
			C2D_DrawImage(sprites[SPRITE_BOTTOM].image,&sprites[SPRITE_BOTTOM].params,NULL);
			if (don_cnt>0)C2D_DrawEllipseSolid(55,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));

			//タッチエフェクト
			if (tch_cnt>0){
				C2D_SpriteSetPos(&sprites[SPRITE_TOUCH],memtch_x,memtch_y);
				C2D_DrawImage(sprites[SPRITE_TOUCH].image,&sprites[SPRITE_TOUCH].params,NULL);
			}

			if ((loadend == 3)|| (loadend>0&&key&KEY_SELECT)){
				if (check_dsp1())scene_state = SCENE_SELECTSONG;
				else { 
					warning = WARNING_DSP1;
					scene_state = SCENE_WARNING; 
				}
			}
			break;
		case SCENE_WARNING:		//警告画面

			//下画面
			C2D_TargetClear(bottom,C2D_Color32(0x42,0x42,0x42,0xFF));
			C3D_FrameDrawOn(bottom);
			C2D_SceneTarget(bottom);

			switch (warning){
			case WARNING_DSP1:
				tmp = message_window(tp,key,TEXT_WARNING_DSP1);
				break;

			case WARNING_WAVE_NO_EXIST:
				tmp = message_window(tp,key,TEXT_WARNING_WAVE_NO_EXIST);
				break;

			case WARNING_WAVE_NOT_OGG:
				tmp = message_window(tp,key,TEXT_WARNING_WAVE_NOT_OGG);
				break;

			case WARNING_TJA_NOT_EXIST:
				tmp = message_window(tp,key,TEXT_WARNING_TJA_NOT_EXIST);
				break;
			}
			if (tmp == 1 || key&KEY_A){
				scene_state = SCENE_SELECTSONG;
				warning = -1;
			}
			break;
		case SCENE_SELECTSONG:	//選曲

			aptSetSleepAllowed(true);
			if (cnt == 0){
				select_ini();
				set_measure();
				bgcnt = -1;
				if (isAniBg)C3D_TexDelete(sprites[SPRITES_NUMER-1].image.tex);
				isAniBg = false;
				BeforeCombo=-1; init_score();
			}

			if (keyhold&KEY_L&&keyhold&KEY_R&&(key&KEY_L || key&KEY_R))bottaikoview = !bottaikoview;
			if (bottaikoview){

				draw_select_text(0,0,"Credits / クレジット");
				draw_select_text(0,20,"Togetoge - The creator of TJAPlayer for 3DS.\nTomo-Tg - Found a problem.");

				draw_select_text(0,60,"Library / 使用したライブラリ");
				draw_select_text(0,80,"spng, citro2d, citro3d, libctru, vorbisidec,\nlibogg, mpg123, jansson");
				draw_select_text(0,224,Text[Option.lang][TEXT_LANDR]);
				if (tp.px != 0&&tp.py != 0){

					PreTouch_x = touch_x,PreTouch_y = touch_y;
					touch_x = tp.px,touch_y = tp.py;

					if ((key&KEY_TOUCH || 
						pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)> 20.0)&&
						(touch_x-160)*(touch_x-160)+(touch_y-135)*(touch_y-135)<= 105 * 105&&touch_cnt<2){
						++isDon;
						tch_cnt = 6;
						memtch_x = touch_x,memtch_y = touch_y;
						++touch_cnt;
					}
					else if ((key&KEY_TOUCH ||
						pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)> 20.0)&&
						touch_cnt<2){
						++isKatsu;
						tch_cnt = 6;
						memtch_x = touch_x,memtch_y = touch_y;
						++touch_cnt;
					}
				}
				else {
					touch_x = 0,touch_y = 0,touch_cnt = 0,PreTouch_x = 0,PreTouch_y = 0;
				}
				button_game(&isDon,&isKatsu,Option,key);
				if (isKatsu>0){
					katsu_cnt = 30;
					don_cnt = 0;
					play_sound(SOUND_KATSU);		//カツ
				}
				if (isDon>0){
					katsu_cnt = 0;
					don_cnt = 30;
					play_sound(SOUND_DON);		//ドン
				}

				//下画面
				if (katsu_cnt>0)C2D_TargetClear(bottom,C2D_Color32(0x73,0xF7,0xEF,0xFF));
				else C2D_TargetClear(bottom,C2D_Color32(0xFF,0xE7,0x8C,0xFF));
				C3D_FrameDrawOn(bottom);
				C2D_SceneTarget(bottom);
				C2D_DrawImage(sprites[SPRITE_BOTTOM].image,&sprites[SPRITE_BOTTOM].params,NULL);
				if (don_cnt>0)C2D_DrawEllipseSolid(55,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));

				//タッチエフェクト
				if (tch_cnt>0){
					C2D_SpriteSetPos(&sprites[SPRITE_TOUCH],memtch_x,memtch_y);
					C2D_DrawImage(sprites[SPRITE_TOUCH].image,&sprites[SPRITE_TOUCH].params,NULL);
				}
			}
			else {
				disp_file_list();
				get_SelectedId(&SelectedSong,&course);

				C2D_TargetClear(bottom,C2D_Color32(0x42,0x42,0x42,0xFF));
				C3D_FrameDrawOn(bottom);
				C2D_SceneTarget(bottom);
				draw_option(tp.px,tp.py,key,sprites);

				if (key&KEY_UP)		update_cursor(KEY_UP);
				if (key&KEY_DOWN)		update_cursor(KEY_DOWN);
				if (key&KEY_RIGHT)		update_cursor(KEY_RIGHT);
				if (key&KEY_LEFT)		update_cursor(KEY_LEFT);
				if (key&KEY_A)		update_cursor(KEY_A);
				if (key&KEY_B)		update_cursor(KEY_B);
				if (keyhold&KEY_SELECT&&key&KEY_X){
					char abs_path[521];
					snprintf(abs_path,sizeof(abs_path),"%s/%s_0_gd.bin",SelectedSong.path,SelectedSong.tja);
					if(exist_file(abs_path))remove(abs_path);
					snprintf(abs_path,sizeof(abs_path),"%s/%s_1_gd.bin",SelectedSong.path,SelectedSong.tja);
					if(exist_file(abs_path))remove(abs_path);
					snprintf(abs_path,sizeof(abs_path),"%s/%s_2_gd.bin",SelectedSong.path,SelectedSong.tja);
					if(exist_file(abs_path))remove(abs_path);
					snprintf(abs_path,sizeof(abs_path),"%s/%s_3_gd.bin",SelectedSong.path,SelectedSong.tja);
					if(exist_file(abs_path))remove(abs_path);
					snprintf(abs_path,sizeof(abs_path),"%s/%s_4_gd.bin",SelectedSong.path,SelectedSong.tja);
					if(exist_file(abs_path))remove(abs_path);
					snprintf(abs_path,sizeof(abs_path),"%s/%s_5_gd.bin",SelectedSong.path,SelectedSong.tja);
					if(exist_file(abs_path))remove(abs_path);
					snprintf(abs_path,sizeof(abs_path),"%s/%s_6_gd.bin",SelectedSong.path,SelectedSong.tja);
					if(exist_file(abs_path))remove(abs_path);
				}

				if (get_isGameStart()){
					scene_state = SCENE_MAINLOAD; cnt = -1;
					init_dan_conditions();
				}
			}
			isPause = false;
			if (loadend == 3&&key&KEY_START)isExit = true;
			break;
		case SCENE_MAINLOAD:	 //ロード中

			draw_select_text(0,225,"Chart Loading...");
			C3D_FrameEnd(0);
			memtch_x=0,memtch_y=0,read_data.px=0,read_data.py=0;
			if (Option.edit == 1){
				white_tja(SelectedSong);
				set_SelectedId();
				cnt = -1;
				scene_state = SCENE_SELECTSONG;
			}
			/*else if (Option.edit == 2){
				conv_tja(SelectedSong);
				set_SelectedId();
				cnt = -1;
				scene_state = SCENE_SELECTSONG;
			}*/
			else {
				rerandom:
				char abs_path[521];
				bool jirodan=true;
				snprintf(abs_path,sizeof(abs_path),"%s/%s_%d_gd.bin",SelectedSong.path,SelectedSong.tja,course);
				befOption = Option; fp_write=NULL; fp_read=NULL;
				if (course!=COURSE_ENDLESSDAN&&Option.player==3){
					fp_read = fopen(abs_path,"rb");
					read_data.count = -59;
					read_data.don=0,read_data.katsu=0;
					befOption = Option;
					if(fp_read!=NULL)fread(&Option,sizeof(OPTION_T),1,fp_read);
					set_option(&Option);
				}
				else if(course==COURSE_ENDLESSDAN){
					Option.player=0;
					set_option(&Option);
				}
				init_tja();
				NOTES_JUDGE_X = 93.f,NOTES_JUDGE_Y = 109.f;
				istjaloaded = load_tja_head(course,SelectedSong);
				//init_main_music();
				if(Option.player==3&&fp_read==NULL)istjaloaded=false;
				if (istjaloaded){
					if(course!=COURSE_ENDLESSDAN){
						BeforeCombo=-1; init_score();
					}
					else init_randan_score();
					get_tja_header(&TJA_Header);
					if(TJA_Header.isHBS){
						Option.judgedelay=0;
						set_option(&Option);
					}
					double preset=TJA_Header.offset;
					if (course!=COURSE_ENDLESSDAN&&!SelectedSong.course_exist[course])load_tja_notes(-1,SelectedSong);
					else load_tja_notes(course,SelectedSong);
					get_tja_header(&TJA_Header);
					if(TJA_Header.course==COURSE_DAN&&TJA_Header.offset!=preset)jirodan=false;
					init_notes(TJA_Header);
					time_ini();
					offset = TJA_Header.offset+Option.offset;
					TotalFailedCount=0,dcd=0,notes_cnt=-1,measure=Option.measure;
					isNotesStart = false,isMusicStart = false,isPlayMain = false;
					FirstMeasureTime=INT_MAX,playcnt=INT_MAX,CurrentTimeMain=-2147483640,ghostnum=0;
				}

				tmp = check_wave(SelectedSong);
				if (!istjaloaded&&course!=COURSE_ENDLESSDAN){
					warning = WARNING_TJA_NOT_EXIST;
					scene_state = SCENE_WARNING;
					select_ini();
					if(fp_read!=NULL){
						Option = befOption;
						set_option(&befOption);
						fclose(fp_read);
					}
				}
				else if (!istjaloaded){
					get_SelectedId(&SelectedSong,&course);
					get_RandomId(&SelectedSong,&course);
					if(isAniBg)C3D_TexDelete(sprites[SPRITES_NUMER-1].image.tex);
					isAniBg=false;
					goto rerandom;
				}
				else if (tmp == -1){
					cnt = -150;
					NOTES_JUDGE_X = 93.f,NOTES_JUDGE_Y = 109.f;
					snprintf(abs_path,sizeof(abs_path),"%s/%s",SelectedSong.path,TJA_Header.bg);
					if (!isAniBg&&exist_file(abs_path)){
						isAniBg = true;
						loadPNGAsC2DImage(&sprites[SPRITES_NUMER-1].image,abs_path,false,400,96,0,0);
						C2D_SpriteSetCenter(&sprites[SPRITES_NUMER-1],0.5f,0.5f);
						bgcnt = 0;
					}
					else if (exist_file(abs_path)==0)isAniBg = false;
					tja_to_notes(isDon,isKatsu,notes_cnt,sprites);
					notes_cnt = 0,scene_state = SCENE_LOADSCRE,DonMeasure = 0.0;
					time_ini();
					if(jirodan==true)play_main_music(&isPlayMain,SelectedSong);
					aptSetSleepAllowed(false);
				}
				else {
					warning = tmp;
					scene_state = SCENE_WARNING;
					select_ini();
					if(fp_read!=NULL){
						Option = befOption;
						set_option(&befOption);
						fclose(fp_read);
					}
				}
				if (befOption.player==3) {
					Option.player=3;
					set_option(&Option);
				}
			}
			break;
		case SCENE_LOADSCRE:
			
			snprintf(get_buffer(),BUFFER_SIZE,"%s: RESET.",Text[Option.lang][TEXT_JUDGE]);
			if(befOption.judgedelay!=Option.judgedelay&&Option.judgedelay==0)draw_select_text(0,0,get_buffer());
			draw_select_text(0,225,"Loading completed.");
			if (tp.px != 0&&tp.py != 0){	//タッチ位置の取得

				PreTouch_x = touch_x,PreTouch_y = touch_y;
				touch_x = tp.px,touch_y = tp.py;

				if ((key&KEY_TOUCH ||
					pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)>20.0)&&
					(touch_x-160)*(touch_x-160)+(touch_y-135)*(touch_y-135)<= 105*105&&TJA_Header.gamemode==0&&touch_cnt<2){
					++isDon;
					tch_cnt = 6;
					memtch_x = touch_x,memtch_y = touch_y;
					++touch_cnt;
				}
				else if ((key&KEY_TOUCH ||
					pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)>20.0)&&
					(touch_x-20)*(touch_x-20)+(touch_y-135)*(touch_y-135)<= 105*105&&TJA_Header.gamemode==3&&touch_cnt<2){
					++isDon;
					tch_cnt = 6;
					memtch_x = touch_x,memtch_y = touch_y;
					++touch_cnt;
				}
				else if ((key&KEY_TOUCH ||
					pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)>20.0)&&
					(touch_x-300)*(touch_x-300)+(touch_y-135)*(touch_y-135)<= 105*105&&TJA_Header.gamemode==3&&touch_cnt<2){
					++isDon;
					tch_cnt = 6;
					memtch_x = touch_x,memtch_y = touch_y;
					++touch_cnt;
				}
				else if ((key&KEY_TOUCH ||
					pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)>20.0)&&
					touch_cnt<2){
					++isKatsu;
					tch_cnt = 6;
					memtch_x = touch_x,memtch_y = touch_y;
					++touch_cnt;
				}
			}
			else {
				touch_x = 0,touch_y = 0,touch_cnt = 0,PreTouch_x = 0,PreTouch_y = 0;
			}
			button_game(&isDon,&isKatsu,Option,key);
			switch(TJA_Header.gamemode){
			case 0:	//taiko
				if (isKatsu>0){
					katsu_cnt = 30;
					don_cnt = 0;
					play_sound(SOUND_KATSU);		//カツ
				}
				if (isDon>0){
					katsu_cnt = 0;
					don_cnt = 30;
					play_sound(SOUND_DON);		//ドン
				}
				break;
			case 3:	//konga
				if (isKatsu>0){
					katsu_cnt = 30;
					don_cnt = 0;
					play_sound(SOUND_CLAP);		//カツ
				}
				if (isDon>0){
					katsu_cnt = 0;
					don_cnt = 30;
					play_sound(SOUND_KONGA);		//ドン
				}
				break;
			}

			//下画面
			if (katsu_cnt>0)C2D_TargetClear(bottom,C2D_Color32(0x73,0xF7,0xEF,0xFF));
			else C2D_TargetClear(bottom,C2D_Color32(0xFF,0xE7,0x8C,0xFF));
			C3D_FrameDrawOn(bottom);
			C2D_SceneTarget(bottom);
			switch(TJA_Header.gamemode){
			case 0:	//taiko
				C2D_DrawImage(sprites[SPRITE_BOTTOM].image,&sprites[SPRITE_BOTTOM].params,NULL);
				if (don_cnt>0)C2D_DrawEllipseSolid(55,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));
				break;
			case 3:	//konga
				C2D_DrawImage(sprites[SPRITE_BOTTOM_2].image,&sprites[SPRITE_BOTTOM_2].params,NULL);
				if (don_cnt>0){
					C2D_DrawEllipseSolid(-85,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));
					C2D_DrawEllipseSolid(195,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));
				}
				break;
			}

			//タッチエフェクト
			if (tch_cnt>0){
				C2D_SpriteSetPos(&sprites[SPRITE_TOUCH],memtch_x,memtch_y);
				C2D_DrawImage(sprites[SPRITE_TOUCH].image,&sprites[SPRITE_TOUCH].params,NULL);
			}

			if (cnt == -60)scene_state = SCENE_MAINGAME;
			break;
		case SCENE_MAINGAME:		//演奏画面

			if (!isPause){
				if (Option.player!=3&&tp.px!=0&&tp.py!=0){

					PreTouch_x = touch_x,PreTouch_y = touch_y;
					touch_x = tp.px,touch_y = tp.py;

					if ((key&KEY_TOUCH || 
						pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)> 20.0)&&
						(touch_x-160)*(touch_x-160)+(touch_y-135)*(touch_y-135)<= 105*105&&TJA_Header.gamemode==0&&touch_cnt<2){
						++isDon;
						tch_cnt = 6;
						memtch_x = touch_x,memtch_y = touch_y;
						++touch_cnt;
					}
					else if ((key&KEY_TOUCH ||
						pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)>20.0)&&
						(touch_x-20)*(touch_x-20)+(touch_y-135)*(touch_y-135)<= 105*105&&TJA_Header.gamemode==3&&touch_cnt<2){
						++isDon;
						tch_cnt = 6;
						memtch_x = touch_x,memtch_y = touch_y;
						++touch_cnt;
					}
					else if ((key&KEY_TOUCH ||
						pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)>20.0)&&
						(touch_x-300)*(touch_x-300)+(touch_y-135)*(touch_y-135)<= 105*105&&TJA_Header.gamemode==3&&touch_cnt<2){
						++isDon;
						tch_cnt = 6;
						memtch_x = touch_x,memtch_y = touch_y;
						++touch_cnt;
					}
					else if ((key&KEY_TOUCH ||
						pow((touch_x-PreTouch_x)*(touch_x-PreTouch_x)+(touch_y-PreTouch_y)*(touch_y-PreTouch_y),0.5)> 20.0)&&
						touch_cnt<2){
						++isKatsu;
						tch_cnt = 6;
						memtch_x = touch_x,memtch_y = touch_y;
						++touch_cnt;
					}
				}
				else {
					touch_x = 0,touch_y = 0,touch_cnt = 0,PreTouch_x = 0,PreTouch_y = 0;
				}
				button_game(&isDon,&isKatsu,Option,key);

				if(Option.player==3){
					isDon=0,isKatsu=0;
					if(read_data.count<=cnt&&fp_read!=NULL){
						isDon=read_data.don,isKatsu=read_data.katsu,memtch_x=read_data.px*2,memtch_y=read_data.py*2;
						if(read_data.px!=0||read_data.py!=0)tch_cnt=6;
						fread(&read_data,sizeof(ghostdata),1,fp_read);
					}
				}

				switch(TJA_Header.gamemode){
				case 0:	//taiko
					if (isKatsu>0){
						katsu_cnt = 30;
						don_cnt = 0;
						play_sound(SOUND_KATSU);		//カツ
					}
					if (isDon>0){
						katsu_cnt = 0;
						don_cnt = 30;
						play_sound(SOUND_DON);		//ドン
					}
					break;
				case 3:	//konga
					if (isKatsu>0){
						katsu_cnt = 30;
						don_cnt = 0;
						play_sound(SOUND_CLAP);		//カツ
					}
					if (isDon>0){
						katsu_cnt = 0;
						don_cnt = 30;
						play_sound(SOUND_KONGA);		//ドン
					}
					break;
				}
			}

			C2D_DrawImage(sprites[SPRITE_TOP_2].image,&sprites[SPRITE_TOP_2].params,NULL);
			C2D_DrawSprite(&sprites[SPRITE_DONCHAN_0+time_count()]);
			if (isAniBg&&bgcnt == 0)C2D_DrawImage(sprites[SPRITES_NUMER-1].image,&sprites[SPRITE_BACKGROUND].params,NULL);
			else C2D_DrawImage(sprites[SPRITE_TOP_3].image,&sprites[SPRITE_TOP_3].params,NULL);
			C2D_DrawImage(sprites[SPRITE_TOP].image,&sprites[SPRITE_TOP].params,NULL);

			//ダンサー表示
			if (!isAniBg&&dance&&course<COURSE_DAN){
				//ダンサーのコマ数調整
				mintime1 = SPRITE_DANCER_0+Skin.d1anime[dancer_time_count(Skin.d1total)];
				mintime2 = SPRITE_DANCER_0+Skin.d2anime[dancer_time_count(Skin.d2total)]+Skin.d1num;
				mintime3 = SPRITE_DANCER_0+Skin.d3anime[dancer_time_count(Skin.d3total)]+Skin.d1num+Skin.d2num;

				//1体目
				C2D_SpriteSetPos(&sprites[mintime1],200,192);
				C2D_DrawSprite(&sprites[mintime1]);
				//2体目
				C2D_SpriteSetPos(&sprites[mintime2],100,192);
				C2D_DrawSprite(&sprites[mintime2]);
				//3体目
				C2D_SpriteSetPos(&sprites[mintime3],300,192);
				C2D_DrawSprite(&sprites[mintime3]);
			}

			draw_lane(sprites,katsu_cnt,don_cnt);
			draw_gauge(sprites);
			draw_emblem(sprites);

			if (isNotesStart){
				tja_to_notes(isDon,isKatsu,notes_cnt,sprites);
				if (!isPause)++notes_cnt;
			}
			draw_score(sprites);
			draw_title();
			if (course==COURSE_DAN||TJA_Header.course==COURSE_ENDLESSDAN)draw_condition();

			//下画面
			if (katsu_cnt>0)C2D_TargetClear(bottom,C2D_Color32(0x73,0xF7,0xEF,0xFF));
			else C2D_TargetClear(bottom,C2D_Color32(0xFF,0xE7,0x8C,0xFF));
			C3D_FrameDrawOn(bottom);
			C2D_SceneTarget(bottom);
			switch(TJA_Header.gamemode){
			case 0:	//taiko
				C2D_DrawImage(sprites[SPRITE_BOTTOM].image,&sprites[SPRITE_BOTTOM].params,NULL);
				if (don_cnt>0)C2D_DrawEllipseSolid(55,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));
				break;
			case 3:	//konga
				C2D_DrawImage(sprites[SPRITE_BOTTOM_2].image,&sprites[SPRITE_BOTTOM_2].params,NULL);
				if (don_cnt>0){
					C2D_DrawEllipseSolid(-85,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));
					C2D_DrawEllipseSolid(195,30,0,210,210,C2D_Color32(0xF7,0x4A,0x21,0x7F));
				}
				break;
			}

			//タッチエフェクト
			if (tch_cnt>0){
				C2D_SpriteSetPos(&sprites[SPRITE_TOUCH],memtch_x,memtch_y);
				C2D_DrawImage(sprites[SPRITE_TOUCH].image,&sprites[SPRITE_TOUCH].params,NULL);
			}
			if(course==COURSE_DAN||TJA_Header.course==COURSE_ENDLESSDAN)dcd=dan_condition();
			if(TotalFailedCount!=dcd&&0<dcd){
				play_sound(SOUND_FAILED);
				TotalFailedCount=dcd;
			}

			if ((key&KEY_SELECT||key&KEY_START)&&(!isPlayMain||ndspChnIsPlaying(CHANNEL))){
				togglePlayback();
				toggle_time(0);
				toggle_time(1);
				isPause = !isPause;
			}

			if (isPause){
				if (Option.measure>0){
					snprintf(get_buffer(),BUFFER_SIZE,"%d / %d小節目",Option.measure,get_edme());
					draw_debug(0,0,get_buffer());
				}

				tmp = pause_window(tp,key);

				switch (tmp){
				case 1:
					isPlayMain = true;
					stopPlayback();
					scene_state = SCENE_MAINLOAD;
					BeforeCombo=-1; init_score();
					if(fp_read!=NULL){
						Option = befOption;
						set_option(&befOption);
						fclose(fp_read);
					}
					if(course==COURSE_ENDLESSDAN)get_SelectedId(&SelectedSong,&course);
					break;
				case 2:
					isPlayMain = true;
					stopPlayback();
					cnt = -1;
					scene_state = SCENE_SELECTSONG;
					if(fp_read!=NULL){
						Option = befOption;
						set_option(&befOption);
						fclose(fp_read);
					}
					break;
				}

				if (tmp>-1){
					togglePlayback();
					toggle_time(0);
					toggle_time(1);
					isPause = !isPause;
					play_sound(SOUND_DON);
				}
				if (keyhold&KEY_DLEFT)--khdcnt;
				else if (keyhold&KEY_DRIGHT)++khdcnt;
				else khdcnt = 0;
				if (Option.player!=3&&key&KEY_DUP)toggle_auto();
				if ((key&KEY_DLEFT||khdcnt<-60)&&Option.player!=3&&
					TJA_Header.course!=COURSE_DAN&&TJA_Header.course!=COURSE_ENDLESSDAN)min_measure();
				if ((key&KEY_DRIGHT||khdcnt>60)&&(Option.measure<get_edme())&&Option.player!=3&&
					TJA_Header.course!=COURSE_DAN&&TJA_Header.course!=COURSE_ENDLESSDAN)plus_measure();
			}

			if(cnt == 0){
				FirstMeasureTime = get_FirstMeasureTime();
				CurrentTimeMain = 0;
			}
			if(cnt>=0){
				DonMeasure+=(get_current_time(TIME_MAINGAME)-CurrentTimeMain)*(NowBPM/240.0);
				CurrentTimeMain = get_current_time(TIME_MAINGAME);
			}
			if(Option.player!=3&&(isDon!=0||isKatsu!=0)){
				if(touch_cnt)write_data[ghostnum]={(int32_t)cnt,(uint8_t)isDon,(uint8_t)isKatsu,(uint8_t)(memtch_x/2),(uint8_t)(memtch_y/2)};
				else write_data[ghostnum]={(int32_t)cnt,(uint8_t)isDon,(uint8_t)isKatsu,0,0};
				if(ghostnum<81919)++ghostnum;
			}

			//譜面が先
			if (offset>0&&(!isNotesStart || !isMusicStart)&& measure<=0){

				if (CurrentTimeMain>=0&&!isNotesStart)isNotesStart = true;
				if (CurrentTimeMain>=offset+FirstMeasureTime&&!isMusicStart){
					isPlayMain = true;
					isMusicStart = true;
				}
			}

			//音楽が先
			else if (offset<=0&&(!isNotesStart || !isMusicStart)&& measure<=0){

				if (CurrentTimeMain>=FirstMeasureTime&&!isPlayMain){
					isPlayMain = true;
					isMusicStart = true;
				}
				if (CurrentTimeMain>=0&&!isNotesStart)isNotesStart = true;
			}
			else if (measure>0&&(!isNotesStart || !isMusicStart)){

				if (CurrentTimeMain>=(starttime()* -1.0)&& !isPlayMain){
					isPlayMain = true;
					isMusicStart = true;
				}
				if (CurrentTimeMain>=0&&!isNotesStart)isNotesStart = true;
			}
			if (playcnt==cnt&&isPlayMain==false){
				isPlayMain = true;
				playcnt=INT_MAX;
			}

			if (TotalBadCount>0){
				char abs_path[521];
				switch (Option.special){
				case 1:
					scene_state = SCENE_RESULT;
					get_tja_header(&TJA_Header);
					TJA_Header.title=SelectedSong.title;
					set_tja_header(&TJA_Header);
					if(course==COURSE_ENDLESSDAN){
						int MaxCourse=-1;
						for(int i=0;i<5;++i){if(SelectedSong.course[i])MaxCourse=i;}
						snprintf(abs_path,sizeof(abs_path),"%s/%s_%d_gd.bin",SelectedSong.path,SelectedSong.tja,MaxCourse);
					}
					else snprintf(abs_path,sizeof(abs_path),"%s/%s_%d_gd.bin",SelectedSong.path,SelectedSong.tja,course);
					cnt = -1;
					fp_write=NULL;
					if(!befOption.isAuto&&!Option.isAuto&&Option.player!=3&&Option.random==0&&ghostnum>0){
						fp_write = fopen(abs_path,"wb");
						fp_read=NULL;
					}
					if(fp_write!=NULL){
						fwrite(&Option,sizeof(OPTION_T),1,fp_write);
						fwrite(write_data,sizeof(ghostdata),ghostnum,fp_write);
						write_data[ghostnum]={2147483647,0,0,0,0};
						fwrite(&write_data[ghostnum],sizeof(ghostdata),1,fp_write);
						fclose(fp_write);
					}
					if(fp_read!=NULL){
						Option = befOption;
						set_option(&befOption);
						fclose(fp_read);
					}
					break;

				case 2:
					isPlayMain = true;
					stopPlayback();
					scene_state = SCENE_MAINLOAD;
					BeforeCombo=-1; init_score();
					if(course==COURSE_ENDLESSDAN)get_SelectedId(&SelectedSong,&course);
					break;
				}
			}
			if ((get_notes_finish()&&!ndspChnIsPlaying(CHANNEL))||(courselife==0&&course==COURSE_TOWER)){
				if(TJA_Header.course==COURSE_ENDLESSDAN&&0>=dcd){
					get_SelectedId(&SelectedSong,&course);
					scene_state = SCENE_MAINLOAD;
				}
				else scene_state = SCENE_RESULT;
				get_tja_header(&TJA_Header);
				TJA_Header.title=SelectedSong.title;
				TJA_Header.subtitle=SelectedSong.subtitle;
				set_tja_header(&TJA_Header);
				char abs_path[521];
				if(course==COURSE_ENDLESSDAN){
					int MaxCourse=-1;
					for(int i=0;i<5;++i){if(SelectedSong.course[i])MaxCourse=i;}
					snprintf(abs_path,sizeof(abs_path),"%s/%s_%d_gd.bin",SelectedSong.path,SelectedSong.tja,MaxCourse);
				}
				else snprintf(abs_path,sizeof(abs_path),"%s/%s_%d_gd.bin",SelectedSong.path,SelectedSong.tja,course);
				fp_write=NULL;
				if(!befOption.isAuto&&!Option.isAuto&&Option.player!=3&&Option.random==0&&ghostnum>0){
					fp_write = fopen(abs_path,"wb");
					fp_read=NULL;
				}
				if(fp_write!=NULL){
					fwrite(&Option,sizeof(OPTION_T),1,fp_write);
					fwrite(write_data,sizeof(ghostdata),ghostnum,fp_write);
					write_data[ghostnum]={2147483647,0,0,0,0};
					fwrite(&write_data[ghostnum],sizeof(ghostdata),1,fp_write);
					fclose(fp_write);
				}
				if(fp_read!=NULL){
					Option = befOption;
					set_option(&befOption);
					fclose(fp_read);
				}
				cnt = -1;
			}

			//コンボボイス
			ComboCnt = combo;
			if(combo>2000)ComboCnt=2000+(combo-2000)*0.1;
			if (!Option.dispFps&&(int)(ComboCnt*0.01)!=BeforeCombo&&combo>=50){
				BeforeCombo = ComboCnt*0.01;
				if(ComboCnt>2900)ComboCnt=2900;
				play_sound(ComboCnt*0.01+(get_isauto()?35:5));
			}
			if (combo<50){
				BeforeCombo = -1;
			}
			aptSetSleepAllowed(isPause);
			break;
		case SCENE_RESULT:

			if (cnt<=0&&!Option.dispFps&&TotalBadCount<=0)play_sound((get_isauto()?66:65));
			stopPlayback();
			draw_gauge_result(sprites);
			draw_result();
			if (key&KEY_START){
				cnt = -1;
				scene_state = SCENE_SELECTSONG;
			}
			break;
		}
		//描画終了
		C3D_FrameEnd(0);
		if (!isPause){
			++cnt;
			if (don_cnt>0)--don_cnt; 
			if (katsu_cnt>0)--katsu_cnt;
			if (tch_cnt>0)--tch_cnt;
		}
	}
	exit_main();
	exit(0);
}

bool isSpecial(){
	return (get_special()>0);
}
void set_result_scene(){scene_state = SCENE_RESULT;}
void play_songs(char* ptr) {
	if(course!=COURSE_DAN){
		return;
	}
	else if(0<dcd){
		scene_state = SCENE_RESULT;
		TJA_HEADER_T TJA_Header;
		get_tja_header(&TJA_Header);
		TJA_Header.title=SelectedSong.title;
		TJA_Header.subtitle=SelectedSong.subtitle;
		set_tja_header(&TJA_Header);
		return;
	}
	playcnt=cnt+150;
	char wavepath[256],abs_path[512];
	strlcpy(wavepath,ptr,sizeof(wavepath));
	snprintf(abs_path,sizeof(abs_path),"%s/%s",SelectedSong.path,wavepath);
	path_play_main_music(&isPlayMain,abs_path);
	isPlayMain=false;
}

bool get_isPause(){
	return isPause;
}
void set_isPause(){
	ndspChnSetPaused(CHANNEL,true);
	home_time(0);
	home_time(1);
	isPause = true;
}
bool get_isMusicStart(){
	return isMusicStart;
}
char *get_buffer(){
	return buffer;
}

int powi(int x,int y){	//なぜかpowのキャストが上手くいかないので整数用powを自作

	int ans = 1;

	for (int i = 0; i<y; ++i){
		ans = ans * x;
	}
	return ans;
}

C2D_TextBuf g_MainText = C2D_TextBufNew(4096);
C2D_Text MainText;

void draw_window_text(float x,float y,const char* text,float* width,float* height,float size = 1.0)noexcept {

	C2D_TextBufClear(g_MainText);
	C2D_TextParse(&MainText,g_MainText,text);
	C2D_TextOptimize(&MainText);

	C2D_TextGetDimensions(&MainText,size,size,width,height);
	C2D_DrawText(&MainText,C2D_WithColor,BOTTOM_WIDTH / 2-*width / 2,y,1.0f,size,size,C2D_Color32f(1.0f,1.0f,1.0f,1.0f));
}

inline int pause_window(touchPosition tp,unsigned int key)noexcept {

	int margin = 20,result = -1,x,y;
	float width,height;

	C2D_DrawRectSolid(margin,margin,0,BOTTOM_WIDTH-margin * 2,BOTTOM_HEIGHT-margin * 2,C2D_Color32f(0,0,0,1));

	draw_window_text(-1,margin+30,Text[get_lang()][TEXT_CONTINUE],&width,&height);		//続ける
	x = BOTTOM_WIDTH / 2-width / 2,y = margin+30;
	if ((y<tp.py&&y+height>tp.py&&x<tp.px&&x+width>tp.px)&& key&KEY_TOUCH)result = 0;

	draw_window_text(-1,margin+80,Text[get_lang()][TEXT_STARTOVER],&width,&height);		//はじめから
	x = BOTTOM_WIDTH / 2-width / 2,y = margin+80;
	if ((y<tp.py&&y+height>tp.py&&x<tp.px&&x+width>tp.px)&& key&KEY_TOUCH)result = 1;

	draw_window_text(-1,margin+130,Text[get_lang()][TEXT_RETURNSELECT],&width,&height);	//曲選択に戻る
	x = BOTTOM_WIDTH / 2-width / 2,y = margin+130;
	if ((y<tp.py&&y+height>tp.py&&x<tp.px&&x+width>tp.px)&& key&KEY_TOUCH)result = 2;

	return result;
}

inline int message_window(touchPosition tp,unsigned int key,int text){

	int margin = 20,result = -1,x,y;
	float width,height;

	C2D_DrawRectSolid(margin,margin,0,BOTTOM_WIDTH-margin * 2,BOTTOM_HEIGHT-margin * 2,C2D_Color32f(0,0,0,1));
	draw_window_text(-1,margin+50,Text[get_lang()][text],&width,&height,0.5);

	draw_window_text(-1,margin+150,"OK",&width,&height);
	x = BOTTOM_WIDTH / 2-width / 2,y = margin+150;
	if ((y<tp.py&&y+height>tp.py&&x<tp.px&&x+width>tp.px)&& key&KEY_TOUCH)result = 1;

	return result;
}

int exist_file(const char* path){

    FILE* fp = fopen(path,"r");
    if (fp == NULL){
        return 0;
    }
    fclose(fp);
    return 1;
}

double starttime(){
	return get_StartTime();
}
