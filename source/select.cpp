#include "header.h"
#include "main.h"
#include "select.h"
#include "tja.h"
#include "audio.h"
#include "notes.h"
#include "option.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <jansson.h>
#include <stdlib.h>
#include <time.h>

void load_file_list(const char* path),set_genres();

std::vector<LIST_T> List;
GENRE_T Genre[GENRE_MAX];
extern C2D_Font font;
char buf_select[256];
int SongNumber=0;		//曲の総数
int GenreNumber=0;		//ジャンルの総数
int ClosedSongNumber=0;	//閉じたジャンル内の曲数
int GenreCount=0,SongCount=0,cursor=0,course_cursor=0,course_count=0,SelectedId=0,SelectedGenreId=0,course=COURSE_ONI,loadend=0;
bool isSelectCourse=false,isCursorGenre=false,isGameStart=false;

static void sort_genre_dfs(int id, int count, const std::vector<std::vector<int> >& children, bool visited[], std::vector<int>& sorted) {
	if (id < 0 || id >= count || visited[id]) return;
	visited[id] = true;
	sorted.push_back(id);
	for (size_t i = 0; i < children[id].size(); ++i) {
		sort_genre_dfs(children[id][i], count, children, visited, sorted);
	}
}

void sort_list() {	//ジャンルを親子関係に従って並べ替え、曲も新しいジャンル順に並べ替える

	// 元の配列番号を維持したまま親子関係をたどる。
	std::vector<std::vector<int> > children(GenreCount);
	std::vector<int> sorted;
	bool visited[GENRE_MAX] = {};
	int old_to_new[GENRE_MAX];

	for (int i = 0; i < GenreCount; ++i) {
		int parent = Genre[i].parent_genre;
		if (parent >= 0 && parent < GenreCount && parent != i) {
			children[parent].push_back(i);
		}
	}

	// DFSで親ジャンルの直後に子孫ジャンルを配置する。
	// まず親を持たないジャンルから開始する。
	for (int i = 0; i < GenreCount; ++i) {
		int parent = Genre[i].parent_genre;
		if (parent < 0 || parent >= GenreCount || parent == i) {
			sort_genre_dfs(i, GenreCount, children, visited, sorted);
		}
	}
	// 循環参照などで親をたどれなかったジャンルも欠落させない。
	for (int i = 0; i < GenreCount; ++i) {
		sort_genre_dfs(i, GenreCount, children, visited, sorted);
	}

	for (int i = 0; i < GenreCount; ++i) old_to_new[sorted[i]] = i;

	std::vector<GENRE_T> reordered(GenreCount);
	for (int i = 0; i < GenreCount; ++i) reordered[i] = Genre[sorted[i]];
	for (int i = 0; i < GenreCount; ++i) {
		int old_parent = reordered[i].parent_genre;
		reordered[i].parent_genre =
			(old_parent >= 0 && old_parent < GenreCount && old_parent != sorted[i])
			? old_to_new[old_parent] : -1;
	}
	for (int i = 0; i < GenreCount; ++i) Genre[i] = reordered[i];

	// 楽曲側のジャンル番号も新しい配列番号に合わせる
	for (unsigned int i = 0; i < List.size(); ++i) {
		int old_genre = List[i].genre;

		if (old_genre >= 0 && old_genre < GenreCount) {
			List[i].genre = old_to_new[old_genre];
		}
	}
	
	// ジャンル番号を付け替えた後、同じジャンル内の曲順は維持して安定ソートする。
	std::stable_sort(List.begin(), List.end(), [](const LIST_T& a, const LIST_T& b) {
		int ag = (a.genre >= 0 && a.genre < GenreCount) ? a.genre : INT_MAX;
		int bg = (b.genre >= 0 && b.genre < GenreCount) ? b.genre : INT_MAX;
		return ag < bg;
	});
}

void load_file_main(void *arg) {

	u8 Model;
	PTMSYSM_CheckNew3DS(&New);
	CFGU_GetSystemModel(&Model);
	if(!New&&(Model==CFG_MODEL_N2DSXL||Model==CFG_MODEL_N3DSXL||Model==CFG_MODEL_N3DS))isEmu=true;
	load_combo();
	newfont();
	List.clear();
	if(New)List.reserve(LIST_MAX);
	else List.reserve(4096);
	load_file_list(DEFAULT_DIR);
	set_genres();
	SongNumber=SongCount;
	GenreNumber=GenreCount;
	if (SongNumber==0) {
		load_file_list(NOTDEF_DIR);
	}
	SongNumber=SongCount;
	GenreNumber=GenreCount;
	sort_list();
	loadend=3;
}

void load_genre_file(int id) {

	json_t* json;
	json_error_t error_json;
	char tmp[256];
	char abs_path[512];

	snprintf(abs_path,sizeof(abs_path),"%s/%s",Genre[id].path,GENRE_FILE);
	json=json_load_file(abs_path,0,&error_json);

	strlcpy(Genre[id].name,"Genre",256);
	Genre[id].genre_color=0x111111;
	Genre[id].font_color=0xffffff;

	if (json!=NULL) {

		Genre[id].isOpened=false;
		strlcpy(Genre[id].name,json_string_value(json_object_get(json,"GenreName")),sizeof(Genre[id].name));
		strlcpy(tmp,json_string_value(json_object_get(json,"GenreColor")),sizeof(tmp));
		if (tmp[0]=='#') tmp[0]=' ';
		Genre[id].genre_color=strtol(tmp,NULL,16);
		strlcpy(tmp,json_string_value(json_object_get(json,"FontColor")),sizeof(tmp));
		if (tmp[0]=='#') tmp[0]=' ';
		Genre[id].font_color=strtol(tmp,NULL,16);
	}
	if (json==NULL) {	//開けなかった時
	}
	json_decref(json);
}

inline void load_file_list(const char* path) {

	DIR* dir;
	struct dirent* dp;

	if ((dir=opendir(path))!=NULL) {

		char filename[512];
		while ((dp=readdir(dir))!=NULL) {

			strlcpy(filename,path,sizeof(filename));
			strcat(filename,"/");
			strcat(filename,dp->d_name);
			struct stat st;
			stat(filename,&st);

			if ((st.st_mode & S_IFMT)!=S_IFDIR) {

				if (strstr(dp->d_name,".tja")!=NULL&&strstr(dp->d_name,"_gd.bin")==NULL) {

					List.emplace_back();
					LIST_T& item = List.back();
					strlcpy(item.tja,dp->d_name,sizeof(item.tja));
					strlcpy(item.path,path,sizeof(item.path));
					item.genre=GENRE_MAX+1;
					if(!load_tja_head_simple(&item)){
						conv_tja(item); load_tja_head_simple(&item);
					}
					if(!isEx&&item.side==2)List.pop_back();
					else if(isEx&&item.side==1)List.pop_back();
					else {loadend=1; ++SongCount;}
				}
				if (strstr(dp->d_name,GENRE_FILE)!=NULL) {

					strlcpy(Genre[GenreCount].path,path,sizeof(Genre[0].path));
					load_genre_file(GenreCount);
					++GenreCount;
					SongNumber=SongCount;
				}
			}
			else {
				load_file_list(filename);
			}
		}
	}
	closedir(dir);
}

void set_genres() {

	for(int i=0;i<GenreCount;++i) {
		for(int j=0;j<GenreCount;++j) {
			if(i!=j&&strstr(Genre[j].path,Genre[i].path)!=NULL)Genre[j].parent_genre=i;
		}
	}
	for(int i=0;i<GenreCount;++i) {
		for(int j=0;j<SongCount;++j) {
			if(strstr(List[j].path,Genre[i].path)!=NULL&&strlen(Genre[List[j].genre].path)<strlen(Genre[i].path))List[j].genre=i;
		}
	}
}

void draw_select_box(float x,float y,float w,float h,int color= 0x424242) {

	float r=((color >> 16) & 0xFF)/255.0;
	float g=((color >> 8) & 0xFF)/255.0;
	float b=((color >> 0) & 0xFF)/255.0;
	C2D_DrawRectangle(x,y,0,w,h,C2D_Color32f(r,g,b,1),C2D_Color32f(r,g,b,1),C2D_Color32f(r,g,b,1),C2D_Color32f(r,g,b,1));
}

void disp_file_list() {

	OPTION_T Option;
	get_option(&Option);
	int n=0,g=0,	//コース用調整、ジャンル用調整
	SNum=0;
	bool genre_drawn[GENRE_MAX]={},isSearch=false,isSubT=false;
	course_count=0;
	const char* firstTwo=Option.SongTitle;

	isSearch=((strcmp(Option.SongTitle,"\0")!=0) ? true : false);
	isSubT=((strncmp("--",Option.SongTitle,2)==0) ? true : false);
	for (int i=0;i<SongCount;++i) {
		if (isSearch &&
			((isSubT && strstr(List[i].subtitle,firstTwo+2)==NULL) ||
			(!isSubT && strstr(List[i].title,Option.SongTitle)==NULL))) {
			continue;
		}
		++SNum;
	}
	if (isSearch) {
		if (cursor>0) cursor=-1 * (SNum+GenreCount-ClosedSongNumber-1);
		if (cursor<-1 * (SNum+GenreCount-ClosedSongNumber-1)) cursor=0;
	}
	else {
		if (cursor>0) cursor=-1 * (SongCount+GenreCount-ClosedSongNumber-1);
		if (cursor<-1 * (SongCount+GenreCount-ClosedSongNumber-1)) cursor=0;
	}
	ClosedSongNumber=0;

	for (int i=0;i<SongCount;++i) {

		if (isSearch &&
			((isSubT && strstr(List[i].subtitle,firstTwo+2)==NULL) ||
			(!isSubT && strstr(List[i].title,Option.SongTitle)==NULL))) {
			continue;
		}
		bool can_show_song = true;

		if (List[i].genre != GENRE_MAX+1 &&
			List[i].genre >= 0 && List[i].genre < GenreCount) {
		
			// 現在のジャンルから親ジャンルをたどり、ルートから順番に処理する。
			int chain[GENRE_MAX];
			int chain_count = 0;
			int current = List[i].genre;
		
			while (current >= 0 && current < GenreCount && chain_count < GENRE_MAX) {
		
				chain[chain_count++] = current;
				current = Genre[current].parent_genre;
			}
		
			for (int j=chain_count-1; j>=0; --j) {
		
				int genre_id = chain[j];
				int parent = Genre[genre_id].parent_genre;
		
				// 親ジャンルが閉じている場合、子ジャンル以下は表示しない。
				if (parent >= 0 && parent < GenreCount &&
					!Genre[parent].isOpened) {
		
					can_show_song = false;
					break;
				}
		
				// ジャンル見出しは楽曲の有無に関係なく、一度だけ描画する。
				if (!genre_drawn[genre_id]) {
		
					genre_drawn[genre_id] = true;
					++g;
		
					if ((n+g+cursor) * 20+60 >= 0 && (n+g+cursor) * 20+60 <= TOP_HEIGHT) {
		
						draw_select_box(30,(n+g+cursor-1) * 20+60-3,320,20,Genre[genre_id].genre_color);
						snprintf(buf_select,sizeof(buf_select),"%s",Genre[genre_id].name);
						draw_select_text(30,(n+g+cursor-1) * 20+60,buf_select,Genre[genre_id].font_color);
					}
		
					if (n+g-1 == (cursor * -1)) {
		
						SelectedGenreId = genre_id;
						isCursorGenre = true;
					}
				}
		
				// 自身が閉じている場合、その中の楽曲と子ジャンルを隠す。
				if (!Genre[genre_id].isOpened) {
					can_show_song = false;
					break;
				}
			}
		}
		
		if ((n+g+cursor) * 20+60 >= 0 && (n+g+cursor) * 20+60 <= TOP_HEIGHT) {
			if (List[i].genre==GENRE_MAX+1 || can_show_song) {

				snprintf(buf_select,sizeof(buf_select),"%s",List[i].title);
				int x=(List[i].genre!=GENRE_MAX+1) * 25+30;
				draw_select_text(x,(n+g+cursor) * 20+60,buf_select,0xffffff,true);

				if (i+g!=(cursor * -1)) {
					snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_ONI]);
					draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				}
			}
		}

		if (List[i].genre!=GENRE_MAX+1 && !can_show_song) {

			++ClosedSongNumber;
			continue;
		}

		++n;

		if (n+g-1==(cursor * -1)) {

			SelectedId=i;
			int level;
			isCursorGenre=false;

			if (List[i].course[COURSE_ENDLESSDAN]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_ENDLESSDAN;
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_ENDLESS]);
				++n;
				++course_count;
			}

			if (List[i].course[COURSE_DAN]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_DAN;
				level=List[i].level[COURSE_DAN];
				if (level>10) level=10;
				for (int j=0;j<level;++j) {
					draw_select_text(200+j * 10,(n+g+cursor) * 20+60,"★");
				}
				for (int j=0;j<(10-level);++j) {
					draw_select_text(200+(j+level) * 10,(n+g+cursor) * 20+60,"・");
				}
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_DAN]);
				snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_DAN]);
				draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				++n;
				++course_count;
			}

			if (List[i].course[COURSE_TOWER]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_TOWER;
				level=List[i].level[COURSE_TOWER];
				if (level>10) level=10;
				for (int j=0;j<level;++j) {
					draw_select_text(200+j * 10,(n+g+cursor) * 20+60,"★");
				}
				for (int j=0;j<(10-level);++j) {
					draw_select_text(200+(j+level) * 10,(n+g+cursor) * 20+60,"・");
				}
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_TOWER]);
				snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_TOWER]);
				draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				++n;
				++course_count;
			}

			if (List[i].course[COURSE_EDIT]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_EDIT;
				level=List[i].level[COURSE_EDIT];
				if (level>10) level=10;
				for (int j=0;j<level;++j) {
					draw_select_text(200+j * 10,(n+g+cursor) * 20+60,"★");
				}
				for (int j=0;j<(10-level);++j) {
					draw_select_text(200+(j+level) * 10,(n+g+cursor) * 20+60,"・");
				}
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_EDIT]);
				snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_EDIT]);
				draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				++n;
				++course_count;
			}

			if (List[i].course[COURSE_ONI]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_ONI;
				level=List[i].level[COURSE_ONI];
				if (level>10) level=10;
				for (int j=0;j<level;++j) {
					draw_select_text(200+j * 10,(n+g+cursor) * 20+60,"★");
				}
				for (int j=0;j<(10-level);++j) {
					draw_select_text(200+(j+level) * 10,(n+g+cursor) * 20+60,"・");
				}
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_ONI]);
				snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_ONI]);
				draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				++n;
				++course_count;
			}

			if (List[i].course[COURSE_HARD]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_HARD;
				level=List[i].level[COURSE_HARD];
				if (level>10) level=10;
				for (int j=0;j<level;++j) {
					draw_select_text(200+j * 10,(n+g+cursor) * 20+60,"★");
				}
				for (int j=0;j<(10-level);++j) {
					draw_select_text(200+(j+level) * 10,(n+g+cursor) * 20+60,"・");
				}
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_HARD]);
				snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_HARD]);
				draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				++n;
				++course_count;
			}

			if (List[i].course[COURSE_NORMAL]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_NORMAL;
				level=List[i].level[COURSE_NORMAL];
				if (level>10) level=10;
				for (int j=0;j<level;++j) {
					draw_select_text(200+j * 10,(n+g+cursor) * 20+60,"★");
				}
				for (int j=0;j<(10-level);++j) {
					draw_select_text(200+(j+level) * 10,(n+g+cursor) * 20+60,"・");
				}
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_NORMAL]);
				snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_NORMAL]);
				draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				++n;
				++course_count;
			}

			if (List[i].course[COURSE_EASY]) {

				if ((n+g+cursor-1)==course_cursor) course=COURSE_EASY;
				level=List[i].level[COURSE_EASY];
				if (level>10) level=10;
				for (int j=0;j<level;++j) {
					draw_select_text(200+j * 10,(n+g+cursor) * 20+60,"★");
				}
				for (int j=0;j<(10-level);++j) {
					draw_select_text(200+(j+level) * 10,(n+g+cursor) * 20+60,"・");
				}
				draw_select_text(80,(n+g+cursor) * 20+60,Text[get_lang()][TEXT_EASY]);
				snprintf(buf_select,sizeof(buf_select),"★x%d",List[i].level[COURSE_EASY]);
				draw_select_text(360,(n+g+cursor) * 20+60,buf_select);
				++n;
				++course_count;
			}

			if (isSelectCourse) {

				draw_select_text(60,(course_cursor+1) * 20+60,">>");
				//snprintf(buf_select,sizeof(buf_select),"%d",course_cursor);
				//draw_select_text(60,(course_cursor+1) * 20+60,buf_select);
			}
		}
	}

	draw_select_text(10,60,">>");
	//snprintf(buf_select,sizeof(buf_select),"isCS:%d SI:%d SGI:%dGf:%d",isCursorGenre,SelectedId,SelectedGenreId,Genre[SelectedGenreId].flag);
	//draw_select_text(0,50,buf_select);
}

void update_cursor(int knd) {

	if (knd==KEY_UP) {
		if (isSelectCourse==false) ++cursor;
		else if (course_cursor>0) --course_cursor;
		play_sound(SOUND_KATSU);
	}
	else if (knd==(int)KEY_DOWN) {
		if (isSelectCourse==false) --cursor;
		else if (course_cursor<(course_count-1)) ++course_cursor;
		play_sound(SOUND_KATSU);
	}
	else if (knd==KEY_RIGHT) {
		if (isSelectCourse==false) cursor -= 5;
		play_sound(SOUND_KATSU);
	}
	else if (knd==KEY_LEFT) {
		if (isSelectCourse==false) cursor += 5;
		play_sound(SOUND_KATSU);
	}
	else if (knd==KEY_A && (course_count!=0 || isCursorGenre)) {
		if (isCursorGenre) Genre[SelectedGenreId].isOpened=!Genre[SelectedGenreId].isOpened;
		else if (isSelectCourse) isGameStart=true;
		else isSelectCourse=true;
		play_sound(SOUND_DON);
	}
	else if (knd==KEY_B) {
		isSelectCourse=false;
		course_cursor=0;
		play_sound(SOUND_KATSU);
	}
}

C2D_TextBuf g_SelectText=C2D_TextBufNew(4096);
C2D_Text SelectText;

void draw_select_text(float x,float y,const char* text,int color,bool isfont) {	//color省略可(0xffffff)

	C2D_TextBufClear(g_SelectText);
	if (isfont) C2D_TextFontParse(&SelectText,font,g_SelectText,text);
	else C2D_TextFontParse(&SelectText,NULL,g_SelectText,text);
	C2D_TextOptimize(&SelectText);
	float r=((color >> 16) & 0xFF)/255.0;
	float g=((color >> 8) & 0xFF)/255.0;
	float b=((color >> 0) & 0xFF)/255.0;
	C2D_DrawText(&SelectText,C2D_WithColor,x,y,1.0f,0.5f,0.5f,C2D_Color32f(r,g,b,1.0f));
}

void draw_result_text(float x,float y,float size,const char* text,int color,bool isfont) {

	C2D_TextBufClear(g_SelectText);
	if (isfont) C2D_TextFontParse(&SelectText,font,g_SelectText,text);
	else C2D_TextFontParse(&SelectText,NULL,g_SelectText,text);
	C2D_TextOptimize(&SelectText);
	float r=((color >> 16) & 0xFF)/255.0;
	float g=((color >> 8) & 0xFF)/255.0;
	float b=((color >> 0) & 0xFF)/255.0;
	C2D_DrawText(&SelectText,C2D_WithColor,x,y,0.5f,size,size,C2D_Color32f(r,g,b,1.0f));
}

void calc_result_text(const char* text,float* width,float* height) {

	C2D_TextBufClear(g_SelectText);
	C2D_TextParse(&SelectText,g_SelectText,text);
	C2D_TextOptimize(&SelectText);
	float size=0.7;
	C2D_TextGetDimensions(&SelectText,size,size,width,height);
}

void draw_option_text(float x,float y,const char* text,bool state,float* width,float* height,float sizex,float sizey) {	//size省略可(0.7)

	C2D_TextBufClear(g_SelectText);
	C2D_TextParse(&SelectText,g_SelectText,text);
	C2D_TextOptimize(&SelectText);
	C2D_TextGetDimensions(&SelectText,sizex,sizey,width,height);

	if (x==-1) x=BOTTOM_WIDTH/2-*width/2;

	if (state==false) {
		C2D_DrawText(&SelectText,C2D_WithColor,x,y,1.0f,sizex,sizey,C2D_Color32f(100.0/255.0,100.0/255.0,100.0/255.0,1.0f));
	}
	else if (state) {
		C2D_DrawText(&SelectText,C2D_WithColor,x,y,1.0f,sizex,sizey,C2D_Color32f(1.0f,1.0f,1.0f,1.0f));
	}	
}

void get_SelectedId(LIST_T* TMP,int* arg) {

	for (int i=0;i<8;++i) {
		TMP->course[i]=List[SelectedId].course[i];
		TMP->course_exist[i]=List[SelectedId].course_exist[i];
		TMP->level[i]=List[SelectedId].level[i];
	}
	strlcpy(TMP->tja,List[SelectedId].tja,strlen(List[SelectedId].tja)+1);
	strlcpy(TMP->path,List[SelectedId].path,strlen(List[SelectedId].path)+1);
	strlcpy(TMP->title,List[SelectedId].title,strlen(List[SelectedId].title)+1);
	strlcpy(TMP->subtitle,List[SelectedId].subtitle,strlen(List[SelectedId].subtitle)+1);
	strlcpy(TMP->wave,List[SelectedId].wave,strlen(List[SelectedId].wave)+1);
	*arg=course;
}

void get_RandomId(LIST_T* TMP,int* arg) {

	bool genrecheck=false;
	int min=0,max=0,select=0;
	for (int i=0;i<SongCount;++i) {
		if(genrecheck==false&&strstr(List[i].path,List[SelectedId].path)!=NULL){
			min=i;
			genrecheck=true;
		}
		else if(genrecheck&&strstr(List[i].path,List[SelectedId].path)==NULL){
			max=i;
			genrecheck=false;
		}
	}
	srand(time(NULL));
	select=min+(rand()%(max-min));
	for (int i=0;i<8;++i) {
		TMP->course[i]=List[select].course[i];
		TMP->course_exist[i]=List[select].course_exist[i];
		TMP->level[i]=List[select].level[i];
	}
	strlcpy(TMP->tja,List[select].tja,strlen(List[select].tja)+1);
	strlcpy(TMP->path,List[select].path,strlen(List[select].path)+1);
	strlcpy(TMP->title,List[select].title,strlen(List[select].title)+1);
	strlcpy(TMP->subtitle,List[select].subtitle,strlen(List[select].subtitle)+1);
	strlcpy(TMP->wave,List[select].wave,strlen(List[select].wave)+1);
	*arg=course;
}

void set_SelectedId() {
	load_tja_head_simple(&List[SelectedId]);
}

bool get_isGameStart() {
	return isGameStart;
}

void select_ini() {
	//cursor=0;
	course_cursor=0;
	course_count=0;
	SelectedId=0;
	SelectedGenreId=0;
	course=COURSE_ONI;
	isSelectCourse=false;
	isCursorGenre=false;
	isGameStart=false;
}
