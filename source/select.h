#pragma once
#include "result.h"

typedef struct {

	int level[8],x,y,genre,side; //tmp;
	char title[256],subtitle[256],path[256],tja[256],wave[256];
	bool course[8],course_exist[8];
} LIST_T;

typedef struct {

	int genre_color,font_color,parent_genre=-1;
	char name[256],path[256];
	bool isOpened;
} GENRE_T;

void load_file_main(void *arg), get_SelectedId(LIST_T *TMP, int *arg), get_RandomId(LIST_T* TMP,int* arg), get_result(RESULT_T *Result), disp_file_list();
void draw_result_text(float x, float y, float size, const char *text, int color = 0xffffff, bool isfont = false), select_ini(), update_cursor(int knd);
void calc_result_text(const char *text, float *width, float *height), set_SelectedId();
void draw_select_text(float x, float y, const char* text, int color = 0xffffff, bool isfont = false);
void draw_option_text(float x, float y, const char *text, bool state, float *width, float *height, float sizex = 0.7, float sizey = 0.7);
bool get_isGameStart();
