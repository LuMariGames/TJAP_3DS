#include "header.h"
#include "main.h"
#include "time.h"
#include "audio.h"
#include "tja.h"
#include "notes.h"
#include "score.h"
#include "vorbis.h"
#include "option.h"

struct {
	int time;
	float movex,movey;
} judgedata;

Thread judgemove;
int balloon[4][256],BalloonCount[4],NowMeCount,JBS=-1,JRS=-1,isgamemode=0,id=0;
double bpm,offset;
constexpr double conbpm=1.0/240.0;
float NowBPM=120.0f;
extern int isBranch,course,stme;
extern double black;
C2D_Font font;

int find_notes_id(int id),find_line_id(),make_roll_start(int NotesId),make_roll_end(int NotesId),
make_balloon_start(int NotesId),sign(double A),make_balloon_end(int NotesId);
void init_notes(TJA_HEADER_T TJA_Header),draw_judge(double CurrentTimeNotes,C2D_Sprite (&sprites)[SPRITES_NUMER]),notes_sort(),delete_roll(int i),
notes_draw(const double CurrentTimeNotes,C2D_Sprite (&sprites)[SPRITES_NUMER]),make_balloon_break(int notesid,int count),delete_notes(int i),draw_lyric_text(const char *text),
notes_calc(int isDon,int isKatsu,double bpm,double CurrentTimeNotes,int cnt,C2D_Sprite (&sprites)[SPRITES_NUMER]);

std::vector<NOTES_T> Notes;
COMMAND_T Command;
BARLINE_T BarLine[BARLINE_MAX];
ROLL_T RollNotes[ROLL_MAX];
BALLOON_T BalloonNotes[BALLOON_MAX];
BRANCH_T Branch;

int MeasureCount,MinMeasureCount,MaxMeasureCount,RollState,NotesCount,JudgeDispknd,JudgeRollState,BalloonBreakCount,
isBalloonBreakDisp=0,PreNotesKnd,isDendenCH,KaDon,
NotesNumber;	//何番目のノーツか
bool isNotesLoad=true,isJudgeDisp=false,isPttBorder=false,isGOGOTime=false,isLevelHold=false,isHBSCROLL=false;
double JudgeMakeTime,JudgeY,JudgeEffectCnt,OffSetTime;

// 風船音符の開始数を取得
int count_balloon_notes(const char* notes){

	int count=0;
	char prev=0;

	for(int i=0;notes[i]!='\0'&&notes[i]!=','&&notes[i]!='\n'&&notes[i]!='/';++i){

		char c=notes[i];
		if((c=='7'||c=='9'||c=='D'||c=='P')&&c!=prev){
			++count;
		}
		prev=c;
	}
	return count;
}

void change_judge(void *arg){
	float movx=judgedata.movex,movy=judgedata.movey;
	for(int i=0;i<judgedata.time;++i){
		while(get_isPause())svcSleepThread(100000);
		NOTES_JUDGE_X+=movx;
		NOTES_JUDGE_Y+=movy;
		svcSleepThread(1000000);
	}
	return;
}

void notes_main(int isDon,int isKatsu,char (&tja_notes)[MEASURE_MAX][NOTES_MEASURE_MAX],MEASURE_T (&Measure)[MEASURE_MAX],int cnt,C2D_Sprite (&sprites)[SPRITES_NUMER]){

	OPTION_T Option;
	TJA_HEADER_T Header;
	get_option(&Option);
	get_tja_header(&Header);
	
	bool isLoadLoop=false;

	//最初の小節のcreate_timeがマイナスだった時用に調整
	double CurrentTimeNotes=OffSetTime=Measure[stme].judge_time-(2.0-offset);
	if(cnt>=0)CurrentTimeNotes=get_current_time(TIME_NOTES)+OffSetTime;
	if(cnt==0)Branch.course=Measure[stme].branch;
	//snprintf(get_buffer(),BUFFER_SIZE,"fmt:%.4f ctm:%.2f ct:%.2f 0ct:%.4f",get_FirstMeasureTime(),CurrentTimeNotes,CurrentTimeNotes-Measure[0].create_time,Measure[stme].create_time);
	//draw_debug(0,185,get_buffer());

	if(isNotesLoad){

		//分岐
		if(Branch.next){

			if(MeasureCount<MEASURE_MAX) ++MeasureCount;
			Branch.next=false;
		}

		//while((Option.tjapsup||isHBSCROLL||Measure[MeasureCount].create_time<=CurrentTimeNotes+(0.005*Option.judgedelay))&&!Branch.wait){
		while(!Branch.wait){

			NotesCount=0;
			if(Measure[MeasureCount].branch!=Branch.course&&Measure[MeasureCount].branch!=-1){

				int branch=Measure[MeasureCount].branch-11;
				if(balloon[branch][0]==-1&&Measure[MeasureCount].command==-1)
					BalloonCount[0]+=count_balloon_notes(tja_notes[Measure[MeasureCount].notes]);
				++MeasureCount;
				continue;
			}

			//ノーツ数の計測
			while(isNotesLoad&&tja_notes[Measure[MeasureCount].notes][NotesCount]!=','&&tja_notes[Measure[MeasureCount].notes][NotesCount]!='\n'&&tja_notes[Measure[MeasureCount].notes][NotesCount]!='/'){

				//生成時に発動する命令
				if(NotesCount==0&&(Measure[MeasureCount].branch==Branch.course||Measure[MeasureCount].branch==-1)){

					get_command_value(tja_notes[Measure[MeasureCount].notes],&Command);
					Command.notes=tja_notes[Measure[MeasureCount].notes];

					switch(Command.knd){
					case COMMAND_END:
						isNotesLoad=false;
						break;
					case COMMAND_BRANCHSTART:

						if(!isLevelHold){

							Branch.knd=Command.val[0];
							Branch.x=Command.val[1];
							Branch.y=Command.val[2];
							Branch.z=Command.val[3];
							Branch.wait=true;
						}
						break;
					case COMMAND_LEVELHOLD:
						isLevelHold=true;
						break;
					case COMMAND_BRANCHEND:
						Branch.wait=true;
						break;
					}
					if(Command.knd!=-1){
						NotesCount=0;
						++MeasureCount;
						if(Branch.wait)break;
						else continue;
					}
				}
				++NotesCount;
			}

			if(isNotesLoad==false||Branch.wait)break;

			//小節線
			int BarLineId=find_line_id();
			if(BarLineId!=-1&&Measure[MeasureCount].isDispBarLine&&Measure[MeasureCount].branch==Branch.course){
				BarLine[BarLineId].flag=true;
				BarLine[BarLineId].scroll=Measure[MeasureCount].scroll*Option.speed;
				BarLine[BarLineId].yscroll=Measure[MeasureCount].yscroll*Option.speed;
				BarLine[BarLineId].measure=MeasureCount;
				BarLine[BarLineId].create_time=CurrentTimeNotes;
				BarLine[BarLineId].isDisp=true;
				if(Measure[MeasureCount].judge_time<Measure[MinMeasureCount].judge_time)BarLine[BarLineId].flag=false;
			}

			int NotesCountMax;
			isLoadLoop=true;

			if(Measure[MeasureCount].firstmeasure!=-1&&get_MeasureId_From_OriginalId(Measure[MeasureCount].firstmeasure)!= -1){

				NotesCountMax=Measure[get_MeasureId_From_OriginalId(Measure[MeasureCount].firstmeasure)].max_notes;
			}
			else {
				NotesCountMax=NotesCount;
			}

			const double MeasureTime=240.0/Measure[MeasureCount].bpm*Measure[MeasureCount].measure;
			double NoteTime=0.0;
			bool isRest=false;
			if(isHBSCROLL)isRest=true;
			for(int i=0;i<NotesCount;++i){

				int knd=ctoi(tja_notes[Measure[MeasureCount].notes][i]);
				if(knd!=0&&Measure[MeasureCount].branch==Branch.course){

					id=find_notes_id(id);

					if(Measure[MeasureCount].judge_time<Measure[MinMeasureCount].judge_time &&
						(knd==NOTES_BALLOON||knd==NOTES_POTATO||knd==NOTES_DENDEN||knd==NOTES_TIMEBOMB)&& Measure[MeasureCount].branch==-1)++BalloonCount[0];
					if(Measure[MeasureCount].judge_time<Measure[MinMeasureCount].judge_time &&
						(knd==NOTES_BALLOON||knd==NOTES_POTATO||knd==NOTES_DENDEN||knd==NOTES_TIMEBOMB)&& Measure[MeasureCount].branch!=-1){
						++BalloonCount[1];
						++BalloonCount[2];
						++BalloonCount[3];
					}
					if(Measure[MeasureCount].judge_time<Measure[MinMeasureCount].judge_time)continue;
					if((knd==NOTES_ROLL||knd==NOTES_BIGROLL||knd==NOTES_BALLOON||knd==NOTES_DENDEN||knd==NOTES_TIMEBOMB)&&(PreNotesKnd==knd)){	//55558のような表記に対応
						continue;
					}
					else if(knd==NOTES_POTATO&&PreNotesKnd==knd)knd=NOTES_PTTBORDER;

					if(Option.random>0){		//ランダム(きまぐれ,でたらめ)
						if(rand()%100<Option.random*100){
							switch(knd){
							case NOTES_DON:knd=NOTES_KATSU;break;
							case NOTES_KATSU:knd=NOTES_DON;break;
							case NOTES_BIGDON:knd=NOTES_BIGKATSU;break;
							case NOTES_BIGKATSU:knd=NOTES_BIGDON;break;
							}
						}
					}
					if(Option.isSwap){	//あべこべ
						switch(knd){
						case NOTES_DON:knd=NOTES_KATSU;break;
						case NOTES_KATSU:knd=NOTES_DON;break;
						case NOTES_BIGDON:knd=NOTES_BIGKATSU;break;
						case NOTES_BIGKATSU:knd=NOTES_BIGDON;break;
						}
					}

					Notes[id].judge_time=Measure[MeasureCount].judge_time+NoteTime;
					Notes[id].move_time=Measure[MeasureCount].move_time;
					if(!isHBSCROLL)Notes[id].create_time=Measure[MeasureCount].create_time+NoteTime;
					Notes[id].num=Measure[MeasureCount].notes;
					Notes[id].scroll=Measure[MeasureCount].scroll*Option.speed;
					Notes[id].yscroll=Measure[MeasureCount].yscroll*Option.speed;
					Notes[id].bpm=Measure[MeasureCount].bpm;
					Notes[id].knd=knd;
					Notes[id].x=512.f;
					Notes[id].y=109.f;
					Notes[id].isDummy=Measure[MeasureCount].isDummy;
					Notes[id].roll_id=-1;
					Notes[id].isThrough=false;

					PreNotesKnd=knd;
					int roll_id=-1;

					switch(Notes[id].knd){

					case NOTES_ROLL:
						RollState=NOTES_ROLL;
						roll_id=make_roll_start(id);
						if(roll_id!=-1){
							Notes[id].roll_id=roll_id;
							Notes[id].flag=true;
						}
						else delete_notes(id);
						break;

					case NOTES_BIGROLL:
						RollState=NOTES_BIGROLL;
						roll_id=make_roll_start(id);
						if(roll_id!=-1){
							Notes[id].roll_id=roll_id;
							Notes[id].flag=true;
						}
						else delete_notes(id);
						break;

					case NOTES_BALLOON:
					case NOTES_POTATO:
					case NOTES_DENDEN:
					case NOTES_TIMEBOMB:
						RollState=NOTES_BALLOON;
						roll_id=make_balloon_start(id);
						if(roll_id!=-1){
							int branch=((Measure[MeasureCount].branch==-1)?0:Measure[MeasureCount].branch-11);
							if(branch!=0&&balloon[branch][0]==-1)branch=0;
							else if(branch==0&&balloon[1][0]!=-1)branch=1;
							BalloonNotes[roll_id].current_hit=0;
							if(balloon[branch][BalloonCount[branch]]>0)BalloonNotes[roll_id].need_hit=balloon[branch][BalloonCount[branch]];
							else BalloonNotes[roll_id].need_hit=5;
							if(branch==0)++BalloonCount[0];
							else {
								++BalloonCount[1];
								++BalloonCount[2];
								++BalloonCount[3];
							}
							Notes[id].roll_id=roll_id;
							Notes[id].flag=true;
						}
						else delete_notes(id);
						break;

					case NOTES_ROLLEND:

						switch(RollState){
						case NOTES_ROLL:
							roll_id=make_roll_end(id);
							if(roll_id!=-1){
								Notes[id].roll_id=roll_id;
								Notes[id].knd=NOTES_ROLLEND;
								RollState=0;
								Notes[id].flag=true;
							}
							else delete_notes(id);
							break;

						case NOTES_BIGROLL:
							roll_id=make_roll_end(id);
							if(roll_id!=-1){
								Notes[id].roll_id=roll_id;
								Notes[id].knd=NOTES_BIGROLLEND;
								RollState=0;
								Notes[id].flag=true;
							}
							else delete_notes(id);
							break;

						case NOTES_BALLOON:
							roll_id=make_balloon_end(id);
							if(roll_id!=-1){
								Notes[id].roll_id=roll_id;
								Notes[id].knd=NOTES_BALLOONEND;
								RollState=0;
								Notes[id].flag=true;
							}
							else delete_notes(id);
							break;

						default:
							roll_id=make_roll_end(id);
							if(roll_id!=-1){
								Notes[id].roll_id=roll_id;
								if(Notes[RollNotes[roll_id].start_id].knd==NOTES_BIGROLL)Notes[id].knd=NOTES_BIGROLLEND;
								else Notes[id].knd=NOTES_ROLLEND;
								RollState=0;
								Notes[id].flag=true;
								break;
							}
							roll_id=make_balloon_end(id);
							if(roll_id!=-1){
								Notes[id].roll_id=roll_id;
								Notes[id].knd=NOTES_BALLOONEND;
								RollState=0;
								Notes[id].flag=true;
							}
							else delete_notes(id);
							break;
						}
						RollState=0;
						break;
					default:
						Notes[id].flag=true;
						break;
					}
					++NotesNumber;
				}
				if(isRest){
					id=find_notes_id(id);
					Notes[id].judge_time=Measure[MeasureCount].judge_time;
					Notes[id].num=Measure[MeasureCount].notes;
					Notes[id].scroll=Measure[MeasureCount].scroll*Option.speed;
					Notes[id].yscroll=Measure[MeasureCount].yscroll*Option.speed;
					Notes[id].bpm=Measure[MeasureCount].bpm;
					Notes[id].knd=NOTES_REST;
					Notes[id].x=512.f;
					Notes[id].y=109.f;
					Notes[id].isDummy=Measure[MeasureCount].isDummy;
					Notes[id].roll_id=-1;
					Notes[id].isThrough=false;
					Notes[id].flag=true;
					++NotesNumber;
					isRest=false;
				}
				NoteTime+=MeasureTime*(1.0/NotesCountMax);
			}
			if(isRest){
				id=find_notes_id(id);
				Notes[id].judge_time=Measure[MeasureCount].judge_time;
				Notes[id].num=Measure[MeasureCount].notes;
				Notes[id].scroll=Measure[MeasureCount].scroll*Option.speed;
				Notes[id].yscroll=Measure[MeasureCount].yscroll*Option.speed;
				Notes[id].bpm=Measure[MeasureCount].bpm;
				Notes[id].knd=NOTES_REST;
				Notes[id].x=512.f;
				Notes[id].y=109.f;
				Notes[id].isDummy=Measure[MeasureCount].isDummy;
				Notes[id].roll_id=-1;
				Notes[id].isThrough=false;
				Notes[id].flag=true;
				++NotesNumber;
			}
			++MeasureCount;
		}
		if(isLoadLoop){
			Notes.resize((size_t)GetNextPowerOf2(id));
			notes_sort();	//ソート
		}
	}

	if(cnt<0)return;
	if(MaxMeasureCount<MeasureCount)MaxMeasureCount=MeasureCount;
	double MaxJudgeTime=0.0;
	int NowMeasure=0,count=1;

	for(int i=0,j=MaxMeasureCount;i<j;++i){	//判定時に発動する命令
		if((Measure[i].branch==Branch.course||Measure[i].branch==-1)&&Measure[i].flag){
			bool NotFalse=false;
			if(Measure[i].command!=-1&&Measure[i].judge_time<=CurrentTimeNotes){
				switch(Measure[i].command){
				case COMMAND_GOGOSTART: {
					isGOGOTime=true;
					break;
				}
				case COMMAND_GOGOEND: {
					isGOGOTime=false;
					break;
				}
				case COMMAND_SECTION: {
					init_branch_section();
					break;
				}
				case COMMAND_BRANCHEND: {
					Branch.course=-1;
					Branch.wait=false;
					break;
				}
				case COMMAND_BRANCHSTART: {
					if(isLevelHold==false&&(Branch.knd!=0||JudgeRollState==-1)){	//連打分岐の時は連打が無くなってから分岐
						Branch.course=start_branch(Branch.knd,Branch.x,Branch.y,Branch.z);
						Branch.next=true;
						Branch.wait=false;
					}
					else NotFalse=true;
					break;
				}
				case COMMAND_NEXTSONG: {
					stop_time(TIME_NOTES);
					get_command_value(tja_notes[Measure[i].notes],&Command);
					char* start=Command.value_s.data();
					char* tp;
					int init=0,diff=0;
					tp=strchr(start, ',');
					count=1;
					while(start!=NULL){
						if(tp!=NULL){
							*tp = '\0';
						}
						if(count==4)play_songs(start);
						else if(count==5)init=atoi(start);
						else if(count==6){
							diff=atoi(start);
							break;
						}
						if(tp!=NULL){
							start=tp+1;
						}
						tp=strchr(start,',');
						count++;
					}
					if(tp!=NULL){
						update_init_score(init,diff);
						strlcpy(Header.title,Command.value_s.data(),strlen(Command.value_s.data())+1);
						set_tja_header(&Header);
					}
					change_time(TIME_NOTES,Measure[i].judge_time-CurrentTimeNotes);
					restart_time(TIME_NOTES);
					break;
				}
				case COMMAND_JPOSSCROLL: {
					get_command_value(tja_notes[Measure[i].notes],&Command);
					judgedata.time=(Command.val[0]-(CurrentTimeNotes-Measure[i].judge_time))*1000*(1.0/Option.musicspeed);
					if(judgedata.time>0&&Measure[MeasureCount].create_time>OffSetTime){
						judgedata.movex=(Command.val[1]*Command.val[3])/judgedata.time;
						judgedata.movey=(Command.val[2]*Command.val[3])/judgedata.time;
						judgemove=threadCreate(change_judge,(void*)(""),8192,0x3e,0,true);
					}
					else {
						NOTES_JUDGE_X+=Command.val[1]*Command.val[3];
						NOTES_JUDGE_Y+=Command.val[2]*Command.val[3];
					}
					break;
				}
				case COMMAND_EXAMa: {
					if(0<dan_condition(0,0,true)){play_sound(SOUND_FAILED);stopPlayback();ndspChnSetPaused(CHANNEL,true);set_result_scene();}
					change_condition(0,tja_notes[Measure[i].notes]);
					break;
				}
				case COMMAND_EXAMb: {
					if(0<dan_condition(1,1,true)){play_sound(SOUND_FAILED);stopPlayback();ndspChnSetPaused(CHANNEL,true);set_result_scene();}
					change_condition(1,tja_notes[Measure[i].notes]);
					break;
				}
				case COMMAND_EXAMc: {
					if(0<dan_condition(2,2,true)){play_sound(SOUND_FAILED);stopPlayback();ndspChnSetPaused(CHANNEL,true);set_result_scene();}
					change_condition(2,tja_notes[Measure[i].notes]);
					break;
				}
				case COMMAND_EXAMd: {
					if(0<dan_condition(3,3,true)){play_sound(SOUND_FAILED);stopPlayback();ndspChnSetPaused(CHANNEL,true);set_result_scene();}
					change_condition(3,tja_notes[Measure[i].notes]);
					break;
				}
				default:
					break;
				}
			}
			if(NotFalse==false&&Measure[i].judge_time<=CurrentTimeNotes)Measure[i].flag=false;
		}
		if(Measure[i].command==-1&&(Measure[i].branch==Branch.course||Measure[i].branch==-1)&&
			MaxJudgeTime<Measure[i].judge_time&&Measure[i].judge_time<=CurrentTimeNotes){
			NowBPM=Measure[i].bpm;
			MaxJudgeTime=Measure[i].judge_time;
			NowMeasure=i;
		}
	}
	send_gogotime(isGOGOTime);

	for(int i=0,j=BARLINE_MAX-1;i<j;++i){
		if(BarLine[i].flag){
			if(!get_isPause()){
				BarLine[i].x=NOTES_JUDGE_X+NOTES_AREA*BarLine[i].scroll*(Measure[BarLine[i].measure].judge_time-CurrentTimeNotes)*(Measure[BarLine[i].measure].bpm*conbpm);
				BarLine[i].y=86.f+(NOTES_JUDGE_Y-109.f)+NOTES_AREA*BarLine[i].yscroll*(Measure[BarLine[i].measure].judge_time-CurrentTimeNotes)*(Measure[BarLine[i].measure].bpm*conbpm);
			}
			if(((BarLine[i].x<0||BarLine[i].x>400)||(BarLine[i].y<-46||BarLine[i].y>240)||((BarLine[i].scroll==0.f&&BarLine[i].yscroll==0.f)||Measure[BarLine[i].measure].bpm==0))&&
				Measure[BarLine[i].measure].judge_time<=(CurrentTimeNotes-Option.judge_range_bad))BarLine[i].flag=BarLine[i].isDisp=false;
			else if(BarLine[i].x<0||BarLine[i].x>400||BarLine[i].y<-46||BarLine[i].y>240)BarLine[i].isDisp=false;
			else BarLine[i].isDisp=true;
			if(BarLine[i].isDisp){
				C2D_DrawRectSolid(BarLine[i].x,BarLine[i].y,0,1,46,C2D_Color32f(1,1,1,1));
				//snprintf(buf_notes,sizeof(buf_notes),"%d",Measure[BarLine[i].measure].branch);
				//draw_debug(BarLine[i].x-10,133,buf_notes);
			}
		}
	}
	if(!get_isPause())notes_calc(isDon,isKatsu,bpm,CurrentTimeNotes,cnt,sprites);
	if(!Option.isStelth)notes_draw(CurrentTimeNotes,sprites);
	draw_emblem(sprites);
	draw_judge(CurrentTimeNotes+(0.005*Option.judgedelay),sprites);

	//割れた風船
	C2D_ImageTint Tint;
	BalloonBreakCount--;
	C2D_AlphaImageTint(&Tint,BalloonBreakCount/40.0);
	switch(isBalloonBreakDisp){
	case NOTES_POTATO:
		C2D_SpriteSetPos(&sprites[SPRITE_POTATO_2],200,0);
		C2D_DrawImage(sprites[SPRITE_POTATO_2].image,&sprites[SPRITE_POTATO_2].params,&Tint);
		break;
	case NOTES_DENDEN:
		C2D_SpriteSetScale(&sprites[SPRITE_RAINBOW],2-(BalloonBreakCount/20.0),1);
		C2D_SpriteSetPos(&sprites[SPRITE_RAINBOW],200,120);
		C2D_DrawImage(sprites[SPRITE_RAINBOW].image,&sprites[SPRITE_RAINBOW].params,&Tint);
		break;
	default:
		C2D_SpriteSetPos(&sprites[SPRITE_BALLOON_6],93.0f,109.f);
		C2D_DrawImage(sprites[SPRITE_BALLOON_6].image,&sprites[SPRITE_BALLOON_6].params,&Tint);
		break;
	}
	if(BalloonBreakCount<=0)isBalloonBreakDisp=0;
	draw_lyric_text(Measure[NowMeasure].lyric.data());

	/*snprintf(get_buffer(),BUFFER_SIZE,"cnt:%d NotesNum:%d",cnt,NotesNumber);
	draw_debug(100,0,get_buffer());
	snprintf(get_buffer(),BUFFER_SIZE,"Bpm:%.1f Measure:%.1f Scroll:%.1f",Measure[MeasureCount].bpm,Measure[MeasureCount].measure,Measure[MeasureCount].scroll);
	draw_debug(0,20,get_buffer());
	snprintf(get_buffer(),BUFFER_SIZE,"Judge:%.3f Create:%.3f",Measure[MeasureCount].judge_time,Measure[MeasureCount].create_time);
	draw_debug(0,40,get_buffer());
	snprintf(get_buffer(),BUFFER_SIZE,"%d:%s",MeasureCount,tja_notes[MeasureCount]);
	draw_debug(0,50,get_buffer());
	snprintf(get_buffer(),BUFFER_SIZE,"Bcourse:%d Mcourse:%d",Branch.course,Measure[MeasureCount].branch);
	draw_debug(250,40,get_buffer());*/
}

inline int find_notes_id(int id){

	for(int i=id,j=Notes.size()-1;i<j;++i){
		if(!Notes[i].flag)return i;
	}
	int i=Notes.size()-1;
	Notes.resize(Notes.size()*2);
	int j=Notes.size()-1;
	while(i<j){
		if(!Notes[i].flag)return i;
		++i;
	}
	return -1;
}

int find_line_id(){

	for(int i=0,j=BARLINE_MAX-1;i<j;i+=4){
		if(!BarLine[i].flag)return i;
		if(!BarLine[i+1].flag)return i+1;
		if(!BarLine[i+2].flag)return i+2;
		if(!BarLine[i+3].flag)return i+3;
	}
	return -1;
}

void make_judge(int knd,const float CurrentTimeNotes){
	isJudgeDisp=true;
	JudgeMakeTime=CurrentTimeNotes;
	JudgeDispknd=knd;
	JudgeY=73;
	JudgeEffectCnt=0;
}

void draw_judge(double CurrentTimeNotes,C2D_Sprite (&sprites)[SPRITES_NUMER]){

	if(isJudgeDisp){

		++JudgeEffectCnt;

		C2D_ImageTint Tint;
		C2D_AlphaImageTint(&Tint,1.0-JudgeEffectCnt*0.05);

		//アニメーション
		if(CurrentTimeNotes-JudgeMakeTime<0.05){
			JudgeY=73+(CurrentTimeNotes-JudgeMakeTime)*140;
			for(int i=0;i<20;++i)C2D_SpriteSetScale(&sprites[SPRITE_COMBO_0+i],1.0f,1.25f-(CurrentTimeNotes-JudgeMakeTime)*5);
		}
		else {
			JudgeY=80;
			for(int i=0;i<20;++i)C2D_SpriteSetScale(&sprites[SPRITE_COMBO_0+i],1.0f,1.0f);
		}

		switch(JudgeDispknd){

		case PERFECT:			//良
			C2D_SpriteSetPos(&sprites[SPRITE_EFFECT_PERFECT],NOTES_JUDGE_X,NOTES_JUDGE_Y);
			C2D_DrawImage(sprites[SPRITE_EFFECT_PERFECT].image,&sprites[SPRITE_EFFECT_PERFECT].params,&Tint);
			C2D_SpriteSetPos(&sprites[SPRITE_JUDGE_PERFECT],NOTES_JUDGE_X,JudgeY+(NOTES_JUDGE_Y-109.f));
			C2D_DrawImage(sprites[SPRITE_JUDGE_PERFECT].image,&sprites[SPRITE_JUDGE_PERFECT].params,NULL);
			break;

		case SPECIAL_PERFECT:	//特良
			C2D_SpriteSetPos(&sprites[SPRITE_EFFECT_SPECIAL_PERFECT],NOTES_JUDGE_X,NOTES_JUDGE_Y);
			C2D_DrawImage(sprites[SPRITE_EFFECT_SPECIAL_PERFECT].image,&sprites[SPRITE_EFFECT_SPECIAL_PERFECT].params,&Tint);
			C2D_SpriteSetPos(&sprites[SPRITE_JUDGE_PERFECT],NOTES_JUDGE_X,JudgeY+(NOTES_JUDGE_Y-109.f));
			C2D_DrawImage(sprites[SPRITE_JUDGE_PERFECT].image,&sprites[SPRITE_JUDGE_PERFECT].params,NULL);
			break;

		case NICE:				//可
			C2D_SpriteSetPos(&sprites[SPRITE_EFFECT_NICE],NOTES_JUDGE_X,NOTES_JUDGE_Y);
			C2D_DrawImage(sprites[SPRITE_EFFECT_NICE].image,&sprites[SPRITE_EFFECT_NICE].params,&Tint);
			C2D_SpriteSetPos(&sprites[SPRITE_JUDGE_NICE],NOTES_JUDGE_X,JudgeY+(NOTES_JUDGE_Y-109.f));
			C2D_DrawImage(sprites[SPRITE_JUDGE_NICE].image,&sprites[SPRITE_JUDGE_NICE].params,NULL);
			break;

		case SPECIAL_NICE:		//特可
			C2D_SpriteSetPos(&sprites[SPRITE_EFFECT_SPECIAL_NICE],NOTES_JUDGE_X,NOTES_JUDGE_Y);
			C2D_DrawImage(sprites[SPRITE_EFFECT_SPECIAL_NICE].image,&sprites[SPRITE_EFFECT_SPECIAL_NICE].params,&Tint);
			C2D_SpriteSetPos(&sprites[SPRITE_JUDGE_NICE],NOTES_JUDGE_X,JudgeY+(NOTES_JUDGE_Y-109.f));
			C2D_DrawImage(sprites[SPRITE_JUDGE_NICE].image,&sprites[SPRITE_JUDGE_NICE].params,NULL);
			break;

		case BAD:				//不可
			C2D_SpriteSetPos(&sprites[SPRITE_JUDGE_BAD],NOTES_JUDGE_X,JudgeY+(NOTES_JUDGE_Y-109.f));
			C2D_DrawImage(sprites[SPRITE_JUDGE_BAD].image,&sprites[SPRITE_JUDGE_BAD].params,NULL);
			break;
		}
		//snprintf(buf_notes,sizeof(buf_notes),"%f",JudgeY);
		//draw_debug(92,JudgeY,buf_notes);
		if(CurrentTimeNotes-JudgeMakeTime>=0.5)isJudgeDisp=false;
	}
}

inline void notes_judge(const float CurrentTimeNotes,int isDon,int isKatsu,int cnt,int branch){

	OPTION_T Option;
	get_option(&Option);

	int CurrentJudgeNotes[2]={ -1,-1 };		//現在判定すべきノーツ ドン,カツ
	double CurrentJudgeNotesLag[2]={ -1,-1 };	//判定すべきノーツの誤差(s)

	JudgeRollState=-1;

	//連打の状態
	for(int i=0,j=ROLL_MAX-1;i<j;++i){

		if(RollNotes[i].flag&&!Notes[RollNotes[i].start_id].isDummy &&
			Notes[RollNotes[i].start_id].judge_time<CurrentTimeNotes &&
			(RollNotes[i].end_id==-1 ||(RollNotes[i].end_id!=-1&&Notes[RollNotes[i].end_id].judge_time>CurrentTimeNotes)))JudgeRollState=RollNotes[i].knd;
	}
	if(JRS!=JudgeRollState&&JudgeRollState!=-1)update_score(ROLL_END);
	JRS=JudgeRollState;

	//風船の処理
	int JudgeBalloonState=-1;
	for(int i=0,j=BALLOON_MAX-1;i<j;++i){

		if(BalloonNotes[i].flag&&!Notes[BalloonNotes[i].start_id].isDummy &&
			Notes[BalloonNotes[i].start_id].judge_time<=CurrentTimeNotes){
			JudgeBalloonState=i;
			break;
		}
	}

	if(Option.isAuto){	//オート

		for(int i=Notes.size()-1,j=0;i>=j;--i){

			if(Notes[i].flag&&!Notes[i].isDummy&&Notes[i].judge_time<=CurrentTimeNotes &&
				Notes[i].isThrough==false&&Notes[i].knd<NOTES_ROLL){

				switch(Notes[i].knd){
				case NOTES_DON:
					play_sound(((isgamemode==0)?SOUND_DON:SOUND_KONGA));
					make_judge(PERFECT,CurrentTimeNotes);
					break;
				case NOTES_BIGDON:
					play_sound(((isgamemode==0)?SOUND_DON:SOUND_KONGA));
					make_judge(SPECIAL_PERFECT,CurrentTimeNotes);
					break;
				case NOTES_KATSU:
					play_sound(((isgamemode==0)?SOUND_KATSU:SOUND_CLAP));
					make_judge(PERFECT,CurrentTimeNotes);
					break;
				case NOTES_BIGKATSU:
					play_sound(((isgamemode==0)?SOUND_KATSU:SOUND_CLAP));
					make_judge(SPECIAL_PERFECT,CurrentTimeNotes);
					break;
				case NOTES_PURPLE:
					play_sound(((isgamemode==0)?SOUND_DON:SOUND_KONGA));
					play_sound(((isgamemode==0)?SOUND_KATSU:SOUND_CLAP));
					make_judge(PERFECT,CurrentTimeNotes);
					break;
				}
				if(Notes[i].knd==NOTES_BIGDON||Notes[i].knd==NOTES_BIGKATSU)update_score(SPECIAL_PERFECT);
				else if(Notes[i].knd==NOTES_DON||Notes[i].knd==NOTES_KATSU||Notes[i].knd==NOTES_PURPLE)update_score(PERFECT);
				delete_notes(i);
			}
		}

		if(JudgeRollState!=-1){	//連打

			if(cnt%Option.rollspeed<=0&&Option.rollspeed!=INT_MAX){

				if(JudgeRollState==NOTES_ROLL){
					update_score(ROLL);
					play_sound(((isgamemode==0)?SOUND_DON:SOUND_KONGA));
				}
				else if(JudgeRollState==NOTES_BIGROLL){
					update_score(BIG_ROLL);
					play_sound(((isgamemode==0)?SOUND_DON:SOUND_CLAP));
				}
			}
		}

		if(JudgeBalloonState!=-1){	//風船

			if(cnt%Option.rollspeed<=0&&Option.rollspeed!=INT_MAX){

				if(Notes[BalloonNotes[JudgeBalloonState].start_id].knd==NOTES_DENDEN &&
					isDendenCH==1){
					play_sound(((isgamemode==0)?SOUND_KATSU:SOUND_CLAP));
					isDendenCH=0;
				}
				else {
					play_sound(((isgamemode==0)?SOUND_DON:SOUND_KONGA));
					isDendenCH=1;
				}

				++BalloonNotes[JudgeBalloonState].current_hit;
				if(BalloonNotes[JudgeBalloonState].current_hit>=BalloonNotes[JudgeBalloonState].need_hit){

					update_balloon_count(BalloonNotes[JudgeBalloonState].need_hit-BalloonNotes[JudgeBalloonState].current_hit);
					update_score(BALLOON_BREAK);	//破裂
					if(BalloonNotes[JudgeBalloonState].current_hit>BalloonNotes[JudgeBalloonState].need_hit)
						BalloonNotes[JudgeBalloonState].current_hit=BalloonNotes[JudgeBalloonState].need_hit;
					make_balloon_break(Notes[BalloonNotes[JudgeBalloonState].start_id].knd,40);
				}
				else update_score(BALLOON);
			}
		}
	}

	else if(!Option.isAuto){			//手動

		for(int j=0,sd=0,sk=0,gn=((isDon>=isKatsu)?isDon:isKatsu);j<gn;++j){

			//判定すべきノーツを検索
			for(int i=Notes.size()-1;i>=0;--i){
	
				if(Notes[i].flag&&!Notes[i].isDummy&&!Notes[i].isThrough){
	
					if(Notes[i].knd==NOTES_DON ||
						Notes[i].knd==NOTES_BIGDON ||
						Notes[i].knd==NOTES_PURPLE ||
						Notes[i].knd==NOTES_BOMB){	//ドン
	
						if(CurrentJudgeNotesLag[0]>fabs(Notes[i].judge_time-CurrentTimeNotes)||
							CurrentJudgeNotesLag[0]==-1){
	
							CurrentJudgeNotes[0]=i;
							CurrentJudgeNotesLag[0]=fabs(Notes[i].judge_time-CurrentTimeNotes);
						}
					}
					if(Notes[i].knd==NOTES_KATSU ||
						Notes[i].knd==NOTES_BIGKATSU ||
						Notes[i].knd==NOTES_PURPLE ||
						Notes[i].knd==NOTES_BOMB){	//カツ
	
						if(CurrentJudgeNotesLag[1]>fabs(Notes[i].judge_time-CurrentTimeNotes)||
							CurrentJudgeNotesLag[1]==-1){
	
							CurrentJudgeNotes[1]=i;
							CurrentJudgeNotesLag[1]=fabs(Notes[i].judge_time-CurrentTimeNotes);
						}
					}
				}
			}
	
			bool isBig,isBomb,isPurple;
			if((isDon>sd&&Notes[CurrentJudgeNotes[0]].knd==NOTES_BIGDON)||(isKatsu>sk&&Notes[CurrentJudgeNotes[1]].knd==NOTES_BIGKATSU))isBig=true;
			else isBig=false;
			if((isDon>sd&&Notes[CurrentJudgeNotes[0]].knd==NOTES_BOMB)||(isKatsu>sk&&Notes[CurrentJudgeNotes[1]].knd==NOTES_BOMB))isBomb=true;
			else isBomb=false;
			if(Notes[CurrentJudgeNotes[0]].knd==NOTES_PURPLE&&Notes[CurrentJudgeNotes[0]].knd==Notes[CurrentJudgeNotes[1]].knd)isPurple=true;
			else {isPurple=false;KaDon=0;}
	
			if(KaDon!=1&&isDon>sd&&CurrentJudgeNotes[0]!=-1){	//ドン
	
				if(isPurple&&KaDon!=2&&CurrentJudgeNotesLag[0]<=Option.judge_range_bad)KaDon=1;
				else if(isBomb&&CurrentJudgeNotesLag[0]<=Option.judge_range_bad){
					delete_notes(CurrentJudgeNotes[0]);
					update_score(BOMB);
					KaDon=0;
				}
				else if(CurrentJudgeNotesLag[0]<=Option.judge_range_perfect){			//良
					delete_notes(CurrentJudgeNotes[0]);
					if(isBig){
						make_judge(SPECIAL_PERFECT,CurrentTimeNotes);
						update_score(SPECIAL_PERFECT);
					}
					else {
						make_judge(PERFECT,CurrentTimeNotes);
						update_score(PERFECT);
					}
					KaDon=0;
				}
				else if(CurrentJudgeNotesLag[0]<=Option.judge_range_nice){	//可
					delete_notes(CurrentJudgeNotes[0]);
					if(isBig){
						make_judge(SPECIAL_NICE,CurrentTimeNotes);
						update_score(SPECIAL_NICE);
					}
					else {
						make_judge(NICE,CurrentTimeNotes);
						update_score(NICE);
					}
					KaDon=0;
				}
				else if(CurrentJudgeNotesLag[0]<=Option.judge_range_bad){	//不可
					make_judge(BAD,CurrentTimeNotes);
					delete_notes(CurrentJudgeNotes[0]);
					update_score(BAD);
					KaDon=0;
				}
				CurrentJudgeNotesLag[0]=-1;
				CurrentJudgeNotes[0]=-1;
				++sd;
			}
			else ++sd;
			if(KaDon!=2&&isKatsu>sk&&CurrentJudgeNotes[1]!=-1){	//カツ

				if(isPurple&&KaDon!=1&&CurrentJudgeNotesLag[1]<=Option.judge_range_bad)KaDon=2;
				else if(isBomb&&CurrentJudgeNotesLag[1]<=Option.judge_range_bad){
					delete_notes(CurrentJudgeNotes[1]);
					update_score(BOMB);
					KaDon=0;
				}
				else if(CurrentJudgeNotesLag[1]<=Option.judge_range_perfect){			//良
					delete_notes(CurrentJudgeNotes[1]);
					if(isBig){
						make_judge(SPECIAL_PERFECT,CurrentTimeNotes);
						update_score(SPECIAL_PERFECT);
					}
					else {
						make_judge(PERFECT,CurrentTimeNotes);
						update_score(PERFECT);
					}
					KaDon=0;
				}
				else if(CurrentJudgeNotesLag[1]<=Option.judge_range_nice){	//可
					delete_notes(CurrentJudgeNotes[1]);
					if(isBig){
						make_judge(SPECIAL_NICE,CurrentTimeNotes);
						update_score(SPECIAL_NICE);
					}
					else {
						make_judge(NICE,CurrentTimeNotes);
						update_score(NICE);
					}
					KaDon=0;
				}
				else if(CurrentJudgeNotesLag[1]<=Option.judge_range_bad){	//不可
					make_judge(BAD,CurrentTimeNotes);
					delete_notes(CurrentJudgeNotes[1]);
					update_score(BAD);
					KaDon=0;
				}
				CurrentJudgeNotesLag[1]=-1;
				CurrentJudgeNotes[1]=-1;
				++sk;
			}
			else ++sk;
		}

		if(JudgeRollState!=-1){	//連打

			for(int i=0,j=(isDon+isKatsu);i<j;++i){
				if(JudgeRollState==NOTES_ROLL&&((isgamemode==3&&i<isDon)||isgamemode==0))update_score(ROLL);
				else if(JudgeRollState==NOTES_BIGROLL&&((isgamemode==3&&i<isKatsu)||isgamemode==0))update_score(BIG_ROLL);
			}
		}

		int dc=0,kc=0;
		while(JudgeBalloonState!=-1&&(dc<isDon||kc<isKatsu)){	//風船

			if(Notes[BalloonNotes[JudgeBalloonState].start_id].knd==NOTES_DENDEN&&kc<isKatsu&&isDendenCH!=0){
				++BalloonNotes[JudgeBalloonState].current_hit;
				++kc;
				isDendenCH=0;
				if(BalloonNotes[JudgeBalloonState].current_hit>=BalloonNotes[JudgeBalloonState].need_hit){

					update_score(BALLOON_BREAK);	//破裂
					make_balloon_break(NOTES_DENDEN,40);
					break;
				}
				else update_score(BALLOON);
			}
			else if(Notes[BalloonNotes[JudgeBalloonState].start_id].knd==NOTES_DENDEN&&dc<isDon&&isDendenCH<=0){
				++BalloonNotes[JudgeBalloonState].current_hit;
				++dc;
				isDendenCH=1;
				if(BalloonNotes[JudgeBalloonState].current_hit>=BalloonNotes[JudgeBalloonState].need_hit){

					update_score(BALLOON_BREAK);	//破裂
					make_balloon_break(NOTES_DENDEN,40);
					break;
				}
				else update_score(BALLOON);
			}
			else if(Notes[BalloonNotes[JudgeBalloonState].start_id].knd!=NOTES_DENDEN&&dc<isDon){
				++BalloonNotes[JudgeBalloonState].current_hit;
				++dc;
				if(BalloonNotes[JudgeBalloonState].current_hit>=BalloonNotes[JudgeBalloonState].need_hit){

					update_score(BALLOON_BREAK);	//破裂
					make_balloon_break(Notes[BalloonNotes[JudgeBalloonState].start_id].knd,40);
					break;
				}
				else update_score(BALLOON);
			}
			else {
				++dc;
				++kc;
			}
		}
	}

	//風船の消去処理
	if(JudgeBalloonState!=-1&&BalloonNotes[JudgeBalloonState].current_hit>=BalloonNotes[JudgeBalloonState].need_hit){

		if(Notes[BalloonNotes[JudgeBalloonState].start_id].knd==NOTES_DENDEN)play_sound(SOUND_DENDENBREAK);
		else play_sound(SOUND_BALLOONBREAK);

		if(BalloonNotes[JudgeBalloonState].end_id!=-1)delete_notes(BalloonNotes[JudgeBalloonState].end_id);
		else delete_notes(BalloonNotes[JudgeBalloonState].start_id);
		update_balloon_count(0);
	}
}

void notes_calc(int isDon,int isKatsu,double bpm,double CurrentTimeNotes,int cnt,C2D_Sprite (&sprites)[SPRITES_NUMER]){

	OPTION_T Option;
	get_option(&Option);
	const float currentTime = (float)CurrentTimeNotes+(0.005*Option.judgedelay);

	for(int i=Notes.size()-1,j=0;i>=j;--i){	//計算
		if(Notes[i].flag){
			if(isHBSCROLL&&CurrentTimeNotes<Notes[i].judge_time&&Notes[i+1].flag){
				Notes[i].hb_time=((Notes[i].judge_time-Notes[i+1].judge_time)*(Notes[i+1].bpm/NowBPM))+Notes[i+1].hb_time;
				Notes[i].x=NOTES_JUDGE_X+NOTES_AREA*Notes[i].scroll*(Notes[i].hb_time-CurrentTimeNotes)*(NowBPM*conbpm);
				Notes[i].y=NOTES_JUDGE_Y+NOTES_AREA*Notes[i].yscroll*(Notes[i].hb_time-CurrentTimeNotes)*(NowBPM*conbpm);
			}
			else if(isHBSCROLL&&CurrentTimeNotes<Notes[i].judge_time){
				Notes[i].hb_time=Notes[i].judge_time;
				Notes[i].x=NOTES_JUDGE_X+NOTES_AREA*Notes[i].scroll*(Notes[i].hb_time-CurrentTimeNotes)*(NowBPM*conbpm);
				Notes[i].y=NOTES_JUDGE_Y+NOTES_AREA*Notes[i].yscroll*(Notes[i].hb_time-CurrentTimeNotes)*(NowBPM*conbpm);
			}
			else if(Notes[i].knd>=NOTES_ROLL||Notes[i].create_time<=currentTime){
				if(Notes[i].move_time==0||(Notes[i].judge_time-Notes[i].move_time)<=CurrentTimeNotes){
					Notes[i].x=NOTES_JUDGE_X+NOTES_AREA*Notes[i].scroll*(Notes[i].judge_time-CurrentTimeNotes)*(Notes[i].bpm*conbpm);
					Notes[i].y=NOTES_JUDGE_Y+NOTES_AREA*Notes[i].yscroll*(Notes[i].judge_time-CurrentTimeNotes)*(Notes[i].bpm*conbpm);
				}
				else {
					Notes[i].x=NOTES_JUDGE_X+NOTES_AREA*Notes[i].scroll*(Notes[i].move_time)*(Notes[i].bpm*conbpm);
					Notes[i].y=NOTES_JUDGE_Y+NOTES_AREA*Notes[i].yscroll*(Notes[i].move_time)*(Notes[i].bpm*conbpm);
				}
			} else {continue;}
			if(Notes[i].x<=-128.f)Notes[i].x=-128.f;
			else if(Notes[i].x>=512.f)Notes[i].x=512.f;
			if(Notes[i].y<=-128.f)Notes[i].y=-128.f;
			else if(Notes[i].y>=512.f)Notes[i].y=512.f;

			switch(Notes[i].knd){
			case NOTES_ROLL:
			case NOTES_BIGROLL:
				if(Notes[i].roll_id!=-1&&RollNotes[Notes[i].roll_id].flag){
					RollNotes[Notes[i].roll_id].start_x=Notes[i].x;
					RollNotes[Notes[i].roll_id].start_id=i;
				}
				if(Notes[i].judge_time<=currentTime&&!Notes[i].isThrough)Notes[i].isThrough=true;
				break;

			case NOTES_ROLLEND:
			case NOTES_BIGROLLEND:
				if(Notes[i].roll_id!=-1&&RollNotes[Notes[i].roll_id].flag){
					RollNotes[Notes[i].roll_id].end_x=Notes[i].x;
					RollNotes[Notes[i].roll_id].end_id=i;
				}
				if(Notes[i].judge_time<=currentTime&&!Notes[i].isThrough)Notes[i].isThrough=true;
				break;

			case NOTES_BALLOON:
			case NOTES_POTATO:
			case NOTES_DENDEN:
			case NOTES_TIMEBOMB:
				if(Notes[i].judge_time<=currentTime){
					Notes[i].x=NOTES_JUDGE_X;
					Notes[i].y=NOTES_JUDGE_Y;
				}
				if(Notes[i].roll_id!=-1){
					BalloonNotes[Notes[i].roll_id].start_id=i;
				}
				break;

			case NOTES_PTTBORDER:
				if(Notes[i].judge_time<=currentTime)isPttBorder=true;
				break;

			case NOTES_BALLOONEND:
				if(Notes[i].roll_id!=-1){
					BalloonNotes[Notes[i].roll_id].end_id=i;
				}
				if(Notes[i].judge_time<=currentTime){
					if(Notes[BalloonNotes[Notes[i].roll_id].start_id].knd==NOTES_TIMEBOMB){
						make_judge(BAD,currentTime);
						update_score(BAD);
					}
					isPttBorder=false;
					delete_notes(i);
				}
				break;

			case NOTES_DON:
			case NOTES_KATSU:
			case NOTES_BIGDON:
			case NOTES_BIGKATSU:
				if(currentTime-Notes[i].judge_time>(Option.judge_range_bad)&&!Notes[i].isThrough){
					if(!Notes[i].isDummy)update_score(THROUGH);
					Notes[i].isThrough=true;
				}
				break;
			case NOTES_PURPLE:
				if(currentTime-Notes[i].judge_time>(Option.judge_range_bad)&&!Notes[i].isThrough){
					if(!Notes[i].isDummy)update_score(THROUGH);
					Notes[i].isThrough=true; KaDon=0;
				}
				break;
			case NOTES_BOMB:
			case NOTES_REST:
				if(currentTime-Notes[i].judge_time>(Option.judge_range_bad)&&!Notes[i].isThrough){
					Notes[i].isThrough=true;
				}
				break;
			}
		}
	}

	for(int i=0,j=Notes.size()-1;i<j;++i){	//連打のバグ回避のためノーツの削除は一番最後

		if(Notes[i].flag&&Notes[i].create_time<=currentTime&&(Notes[i].judge_time<=(currentTime-Option.judge_range_bad))&&
			((Notes[i].x<=-64.f)||(Notes[i].x>=464.f)||(Notes[i].y>=304.f)||(Notes[i].y<=-64.f)||(Notes[i].scroll==0.f&&Notes[i].yscroll==0.f))&&
			Notes[i].knd!=NOTES_ROLL&&Notes[i].knd!=NOTES_BIGROLL){

			if(Notes[i].isThrough==false&&Notes[i].knd<NOTES_ROLL){
				if(!Option.isAuto){
					update_score(THROUGH);
					Notes[i].isThrough=true;
				}
				else {	//オート時はスルー以外良判定に
					if(Notes[i].knd==NOTES_DON||Notes[i].knd==NOTES_KATSU)update_score(PERFECT);
					else if(Notes[i].knd==NOTES_BIGDON||Notes[i].knd==NOTES_BIGKATSU)update_score(SPECIAL_PERFECT);
					if(Notes[i].knd==NOTES_DON||Notes[i].knd==NOTES_BIGDON)play_sound(SOUND_DON);
					if(Notes[i].knd==NOTES_KATSU||Notes[i].knd==NOTES_BIGKATSU)play_sound(SOUND_KATSU);
				}
			}
			delete_notes(i);
		}
	}
	notes_judge(currentTime,isDon,isKatsu,cnt,((Branch.course==-1)?0:Branch.course-11));
}

inline void notes_draw(const double CurrentTimeNotes,C2D_Sprite (&sprites)[SPRITES_NUMER]){

	int notes_y=109;
	C2D_ImageTint DummyTint;

	for(int i=0,j=Notes.size();i<j;++i){	//描画
		if(Notes[i].flag&&Notes[i].create_time<=CurrentTimeNotes){

			//ダミーノーツは半透明にする
			if(Notes[i].isDummy)C2D_AlphaImageTint(&DummyTint,0.5);
			else C2D_AlphaImageTint(&DummyTint,1);

			switch(Notes[i].knd){
			case NOTES_DON:
				sprites[SPRITE_DON].params.pos.x=Notes[i].x;
				sprites[SPRITE_DON].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_DON].image,&sprites[SPRITE_DON].params,&DummyTint);
				break;
			case NOTES_KATSU:
				sprites[SPRITE_KATSU].params.pos.x=Notes[i].x;
				sprites[SPRITE_KATSU].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_KATSU].image,&sprites[SPRITE_KATSU].params,&DummyTint);
				break;
			case NOTES_BIGDON:
				sprites[SPRITE_BIG_DON].params.pos.x=Notes[i].x;
				sprites[SPRITE_BIG_DON].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_BIG_DON].image,&sprites[SPRITE_BIG_DON].params,&DummyTint);
				break;
			case NOTES_BIGKATSU:
				sprites[SPRITE_BIG_KATSU].params.pos.x=Notes[i].x;
				sprites[SPRITE_BIG_KATSU].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_BIG_KATSU].image,&sprites[SPRITE_BIG_KATSU].params,&DummyTint);
				break;
			case NOTES_ROLL:
				if(RollNotes[Notes[i].roll_id].flag){

					double end_x;
					if(RollNotes[Notes[i].roll_id].end_id==-1||RollNotes[Notes[i].roll_id].end_x>=420.0f)end_x=TOP_WIDTH+20.0f;
					else end_x=RollNotes[Notes[i].roll_id].end_x;

					if(Notes[i].scroll>0){
						for(int n=0,m=(end_x-RollNotes[Notes[i].roll_id].start_x)/8.0;n<m;++n){
							sprites[SPRITE_ROLL_INT].params.pos.x=(int)Notes[i].x+8*n;
							sprites[SPRITE_ROLL_INT].params.pos.y=Notes[i].y;
							C2D_DrawImage(sprites[SPRITE_ROLL_INT].image,&sprites[SPRITE_ROLL_INT].params,&DummyTint);
						}
					}
					else if(Notes[i].scroll<0){
						for(int n=0,m=(RollNotes[Notes[i].roll_id].start_x-end_x)/8.0;n<m;++n){
							sprites[SPRITE_ROLL_INT].params.pos.x=(int)Notes[i].x+8*(n*-1);
							sprites[SPRITE_ROLL_INT].params.pos.y=Notes[i].y;
							C2D_DrawImage(sprites[SPRITE_ROLL_INT].image,&sprites[SPRITE_ROLL_INT].params,&DummyTint);
						}
					}
					switch (isgamemode){
					case 0:	//taiko
						sprites[SPRITE_ROLL_START].params.pos.x=Notes[i].x;
						sprites[SPRITE_ROLL_START].params.pos.y=Notes[i].y;
						if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_ROLL_START].image,&sprites[SPRITE_ROLL_START].params,&DummyTint);
						break;
					case 3:	//konga
						sprites[SPRITE_DON].params.pos.x=Notes[i].x;
						sprites[SPRITE_DON].params.pos.y=Notes[i].y;
						if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_DON].image,&sprites[SPRITE_DON].params,&DummyTint);
						break;
					}
				}
				break;
			case NOTES_BIGROLL:
				if(RollNotes[Notes[i].roll_id].flag){

					double end_x;
					if(RollNotes[Notes[i].roll_id].end_id==-1||RollNotes[Notes[i].roll_id].end_x>=420.0f)end_x=TOP_WIDTH+20.0f;
					else end_x=RollNotes[Notes[i].roll_id].end_x;

					if(Notes[i].scroll>0){
						for(int n=0,m=(end_x-RollNotes[Notes[i].roll_id].start_x)/8.0;n<m;++n){
							sprites[SPRITE_BIG_ROLL_INT].params.pos.x=(int)Notes[i].x+8*n;
							sprites[SPRITE_BIG_ROLL_INT].params.pos.y=Notes[i].y;
							C2D_DrawImage(sprites[SPRITE_BIG_ROLL_INT].image,&sprites[SPRITE_BIG_ROLL_INT].params,&DummyTint);
						}
					}
					else if(Notes[i].scroll<0){
						for(int n=0,m=(RollNotes[Notes[i].roll_id].start_x-end_x)/8.0;n<m;++n){
							sprites[SPRITE_BIG_ROLL_INT].params.pos.x=(int)Notes[i].x+8*(n*-1);
							sprites[SPRITE_BIG_ROLL_INT].params.pos.y=Notes[i].y;
							C2D_DrawImage(sprites[SPRITE_BIG_ROLL_INT].image,&sprites[SPRITE_BIG_ROLL_INT].params,&DummyTint);
						}
					}
					switch (isgamemode){
					case 0:	//taiko
						sprites[SPRITE_BIG_ROLL_START].params.pos.x=Notes[i].x;
						sprites[SPRITE_BIG_ROLL_START].params.pos.y=Notes[i].y;
						if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_BIG_ROLL_START].image,&sprites[SPRITE_BIG_ROLL_START].params,&DummyTint);
						break;
					case 3:	//konga
						sprites[SPRITE_BIG_KATSU].params.pos.x=Notes[i].x;
						sprites[SPRITE_BIG_KATSU].params.pos.y=Notes[i].y;
						if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_BIG_KATSU].image,&sprites[SPRITE_BIG_KATSU].params,&DummyTint);
						break;
					}
				}
				break;
			case NOTES_BALLOON:
				if(BalloonNotes[Notes[i].roll_id].current_hit==0){

					sprites[SPRITE_BALLOON].params.pos.x=Notes[i].x;
					sprites[SPRITE_BALLOON].params.pos.y=Notes[i].y;
					if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_BALLOON].image,&sprites[SPRITE_BALLOON].params,&DummyTint);
				}
				else if(BalloonNotes[Notes[i].roll_id].current_hit<=BalloonNotes[Notes[i].roll_id].need_hit*0.2f){

					sprites[SPRITE_BALLOON_1].params.pos.x=93.0f;
					sprites[SPRITE_BALLOON_1].params.pos.y=notes_y;
					C2D_DrawImage(sprites[SPRITE_BALLOON_1].image,&sprites[SPRITE_BALLOON_1].params,NULL);
				}
				else if(BalloonNotes[Notes[i].roll_id].current_hit<=BalloonNotes[Notes[i].roll_id].need_hit*0.4f){

					sprites[SPRITE_BALLOON_2].params.pos.x=93.0f;
					sprites[SPRITE_BALLOON_2].params.pos.y=notes_y;
					C2D_DrawImage(sprites[SPRITE_BALLOON_2].image,&sprites[SPRITE_BALLOON_2].params,NULL);
				}
				else if(BalloonNotes[Notes[i].roll_id].current_hit<=BalloonNotes[Notes[i].roll_id].need_hit*0.6f){

					sprites[SPRITE_BALLOON_3].params.pos.x=93.0f;
					sprites[SPRITE_BALLOON_3].params.pos.y=notes_y;
					C2D_DrawImage(sprites[SPRITE_BALLOON_3].image,&sprites[SPRITE_BALLOON_3].params,NULL);
				}
				else if(BalloonNotes[Notes[i].roll_id].current_hit<=BalloonNotes[Notes[i].roll_id].need_hit*0.8f){

					sprites[SPRITE_BALLOON_4].params.pos.x=93.0f;
					sprites[SPRITE_BALLOON_4].params.pos.y=notes_y;
					C2D_DrawImage(sprites[SPRITE_BALLOON_4].image,&sprites[SPRITE_BALLOON_4].params,NULL);
				}
				else if(BalloonNotes[Notes[i].roll_id].current_hit<=BalloonNotes[Notes[i].roll_id].need_hit){

					sprites[SPRITE_BALLOON_5].params.pos.x=93.0f;
					sprites[SPRITE_BALLOON_5].params.pos.y=notes_y;
					C2D_DrawImage(sprites[SPRITE_BALLOON_5].image,&sprites[SPRITE_BALLOON_5].params,NULL);
				}
				if(BalloonNotes[Notes[i].roll_id].current_hit>=1)update_balloon_count(BalloonNotes[Notes[i].roll_id].need_hit-BalloonNotes[Notes[i].roll_id].current_hit);
				break;
			case NOTES_POTATO:
				if(Notes[i].x!=NOTES_JUDGE_X){

					sprites[SPRITE_POTATO].params.pos.x=Notes[i].x;
					sprites[SPRITE_POTATO].params.pos.y=Notes[i].y;
					if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_POTATO].image,&sprites[SPRITE_POTATO].params,&DummyTint);
				}
				else if(BalloonNotes[Notes[i].roll_id].current_hit<=BalloonNotes[Notes[i].roll_id].need_hit){

					sprites[SPRITE_POTATO_1].params.pos.x=200;
					sprites[SPRITE_POTATO_1].params.pos.y=0;
					C2D_DrawImage(sprites[SPRITE_POTATO_1].image,&sprites[SPRITE_POTATO_1].params,NULL);
					update_balloon_count(BalloonNotes[Notes[i].roll_id].need_hit-BalloonNotes[Notes[i].roll_id].current_hit);
				}
				break;
			case NOTES_DENDEN:
				sprites[SPRITE_DENDEN].params.pos.x=Notes[i].x;
				sprites[SPRITE_DENDEN].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_DENDEN].image,&sprites[SPRITE_DENDEN].params,&DummyTint);
				if(Notes[i].x==NOTES_JUDGE_X)update_balloon_count(BalloonNotes[Notes[i].roll_id].need_hit-BalloonNotes[Notes[i].roll_id].current_hit);
				break;
			case NOTES_TIMEBOMB:
				sprites[SPRITE_TIMEBOMB].params.pos.x=Notes[i].x;
				sprites[SPRITE_TIMEBOMB].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_TIMEBOMB].image,&sprites[SPRITE_TIMEBOMB].params,&DummyTint);
				if(BalloonNotes[Notes[i].roll_id].current_hit>=1)update_balloon_count(BalloonNotes[Notes[i].roll_id].need_hit-BalloonNotes[Notes[i].roll_id].current_hit);
				break;
			case NOTES_ROLLEND:
				sprites[SPRITE_ROLL_END].params.pos.x=Notes[i].x;
				sprites[SPRITE_ROLL_END].params.pos.y=Notes[RollNotes[Notes[i].roll_id].start_id].y;
				C2D_SpriteSetScale(&sprites[SPRITE_ROLL_END],sign(Notes[i].scroll),1);
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_ROLL_END].image,&sprites[SPRITE_ROLL_END].params,&DummyTint);
				break;
			case NOTES_BIGROLLEND:
				sprites[SPRITE_BIG_ROLL_END].params.pos.x=Notes[i].x;
				sprites[SPRITE_BIG_ROLL_END].params.pos.y=Notes[RollNotes[Notes[i].roll_id].start_id].y;
				C2D_SpriteSetScale(&sprites[SPRITE_BIG_ROLL_END],sign(Notes[i].scroll),1);
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_BIG_ROLL_END].image,&sprites[SPRITE_BIG_ROLL_END].params,&DummyTint);
				break;
			case NOTES_BOMB:
				sprites[SPRITE_BOMB].params.pos.x=Notes[i].x;
				sprites[SPRITE_BOMB].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_BOMB].image,&sprites[SPRITE_BOMB].params,&DummyTint);
				break;
			case NOTES_PURPLE:
				sprites[SPRITE_PURPLE].params.pos.x=Notes[i].x;
				sprites[SPRITE_PURPLE].params.pos.y=Notes[i].y;
				if(Notes[i].x>-64.f&&Notes[i].x<464.f&&Notes[i].y<304.f&&Notes[i].y>-64.f)C2D_DrawImage(sprites[SPRITE_PURPLE].image,&sprites[SPRITE_PURPLE].params,&DummyTint);
				break;
			}
		}
	}
}

int get_branch_course(){

	return Branch.course;
}

bool get_isPttBorder(){

	return isPttBorder;
}

int ctoi(char c){

	switch(c){
	case '1':return NOTES_DON;
	case '2':return NOTES_KATSU;
	case '3':
	case 'A':
		return NOTES_BIGDON;
	case '4':
	case 'B':
		return NOTES_BIGKATSU;
	case '5':return NOTES_ROLL;
	case '6':return NOTES_BIGROLL;
	case '7':return NOTES_BALLOON;
	case '8':return NOTES_ROLLEND;
	case '9':return NOTES_POTATO;
	case 'C':return NOTES_BOMB;
	case 'D':return NOTES_TIMEBOMB;
	case 'G':return NOTES_PURPLE;
	case 'P':return NOTES_DENDEN;
	default:return 0;
	}
}

inline void notes_sort(){	//ノーツを出現順にソート
	if(!isHBSCROLL)std::sort(Notes.begin(), Notes.end(), [](const NOTES_T& a, const NOTES_T& b) {return std::tie(b.num,b.judge_time)<std::tie(a.num,a.judge_time);});
	else std::sort(Notes.begin(), Notes.end(), [](const NOTES_T& a, const NOTES_T& b) {
		bool a_is_rest = (a.knd == NOTES_REST);bool b_is_rest = (b.knd == NOTES_REST);
		return std::tie(b.judge_time,b_is_rest)<std::tie(a.judge_time,a_is_rest);});
}

void delete_roll(int i){

	if(i>=0&&i<ROLL_MAX){
		if(RollNotes[i].start_id!=-1&&Notes[RollNotes[i].start_id].flag)delete_notes(RollNotes[i].start_id);
		RollNotes[i].flag=false;
		RollNotes[i].id=-1;
		RollNotes[i].start_x=-1;
		RollNotes[i].start_id=-1;
		RollNotes[i].end_x=-1;
		RollNotes[i].end_id=-1;
		RollNotes[i].knd=-1;
	}
}

inline void init_roll__notes(){

	for(int i=0,j=ROLL_MAX-1;i<j;++i){
		delete_roll(i);
	}
}

inline int find_roll_id(){

	for(int i=0,j=ROLL_MAX-1;i<j;++i){
		if(!RollNotes[i].flag)return i;
	}
	return -1;
}

inline int make_roll_start(int NotesId){

	int id=find_roll_id();
	if(id!=-1){

		RollNotes[id].id=id;
		RollNotes[id].start_x=Notes[NotesId].x;
		RollNotes[id].start_id=NotesId;
		RollNotes[id].knd=Notes[NotesId].knd;
		RollNotes[id].end_x=-1;
		RollNotes[id].flag=true;
		return id;
	}
	else return -1;
}

static int find_roll_end_id(){	//startの値だけ入ってる連打idを返す

	for(int i=0,j=ROLL_MAX-1;i<j;++i){

		if(RollNotes[i].flag &&
			RollNotes[i].start_x!=-1 &&
			RollNotes[i].end_x==-1)return i;
	}
	return -1;
}

inline int make_roll_end(int NotesId){

	int id=find_roll_end_id();
	if(id!=-1){
		RollNotes[id].end_id=NotesId;
		RollNotes[id].end_x=Notes[NotesId].x;
		return id;
	}
	else return -1;
}

inline void make_balloon_break(int notesid,int count){

	isBalloonBreakDisp=notesid;
	BalloonBreakCount=count;
}

void delete_balloon(int i){

	if(i>=0&&i<BALLOON_MAX){
		BalloonNotes[i].flag=false;
		BalloonNotes[i].id=-1;
		BalloonNotes[i].start_id=-1;
		BalloonNotes[i].end_id=-1;
		BalloonNotes[i].current_hit=0;
		BalloonNotes[i].need_hit=5;
		isDendenCH=-1;
	}
}

inline void init_balloon_notes(){

	for(int i=0;i<BALLOON_MAX-1;++i){
		delete_balloon(i);
	}
}

inline int find_balloon_id(){

	for(int i=0,j=BALLOON_MAX-1;i<j;++i){
		if(!BalloonNotes[i].flag)return i;
	}
	return -1;
}

int make_balloon_start(int NotesId){

	int id=find_balloon_id();
	if(id!=-1){

		BalloonNotes[id].id=id;
		BalloonNotes[id].start_id=NotesId;
		BalloonNotes[id].end_id=-1;
		BalloonNotes[id].flag=true;
		return id;
	}
	else return -1;
}

inline int find_balloon_end_id(){	//風船終了が先に登場する可能性を考えて

	for(int i=0,j=BALLOON_MAX-1;i<j;++i){

		if(BalloonNotes[i].flag &&
			BalloonNotes[i].start_id!=-1 &&
			BalloonNotes[i].end_id==-1)return i;
	}
	return -1;
}

int make_balloon_end(int NotesId){

	int id=find_balloon_end_id();
	if(id!=-1)BalloonNotes[id].end_id=NotesId;
	return id;
}

void delete_notes(int i){

	if(i>=0 &&
		Notes[i].roll_id!=-1 &&
		(Notes[i].knd==NOTES_ROLLEND||Notes[i].knd==NOTES_BIGROLLEND)&&
		RollNotes[Notes[i].roll_id].flag==true){	//連打削除

		delete_notes(RollNotes[Notes[i].roll_id].start_id);
		delete_roll(Notes[i].roll_id);
		if(JudgeRollState==-1)update_score(ROLL_END);

	}

	if(i>=0&&Notes[i].roll_id!=-1 &&
		BalloonNotes[Notes[i].roll_id].flag){					//風船削除

		if(Notes[i].knd==NOTES_BALLOONEND){

			if(BalloonNotes[Notes[i].roll_id].start_id!=-1)delete_notes(BalloonNotes[Notes[i].roll_id].start_id);
			delete_balloon(Notes[i].roll_id);
			update_balloon_count(0);
		}
		else if(Notes[i].knd==NOTES_BALLOON||Notes[i].knd==NOTES_POTATO||
			Notes[i].knd==NOTES_DENDEN||Notes[i].knd==NOTES_TIMEBOMB){

			BalloonNotes[Notes[i].roll_id].start_id=-1;
			if(BalloonNotes[Notes[i].roll_id].end_id==-1){
				delete_balloon(Notes[i].roll_id);
			}
		}
	}

	if(i>=0&&i<(int)Notes.size()){
		Notes[i].flag=false;
		Notes[i].num=-1;
		Notes[i].knd=0;
		Notes[i].x=0;
		Notes[i].y=0;
		Notes[i].create_time=-INT_MAX;
		Notes[i].judge_time=0;
		Notes[i].hb_time=0;
		Notes[i].move_time=0;
		Notes[i].bpm=0;
		Notes[i].scroll=0;
		Notes[i].roll_id=-1;
		Notes[i].isThrough=false;
		Notes[i].isDummy=false;
		id=i;
	}
}
bool get_notes_finish(){

	if(isNotesLoad)return false;
	for(int i=0,j=Notes.size()-1;i<j;++i){

		if(Notes[i].flag&&!Notes[i].isThrough)return false;
	}
	return true;
}

C2D_TextBuf g_NotesText=C2D_TextBufNew(4096);
C2D_Text NotesText;

void draw_notes_text(float x,float y,const char *text,float *width,float *height){

	float iw,ih,size=0.6f;
	C2D_TextBufClear(g_NotesText);
	C2D_TextFontParse(&NotesText,font,g_NotesText,text);
	C2D_TextOptimize(&NotesText);
	C2D_TextGetDimensions(&NotesText,0.6f,0.6f,&iw,&ih);
	if(iw>395.0f)size*=(395.0f/iw);
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x-2,y,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x,y-2,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x+2,y,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x,y+2,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x-1,y-1,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x+1,y-1,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x-1,y+1,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x+1,y+1,0.f,size,size,C2D_Color32f(0,0,0,1.0f));
	C2D_DrawText(&NotesText,C2D_WithColor|C2D_AlignRight,x,y,0.f,size,size,C2D_Color32f(1,1,1,1.0f));
}

inline void draw_lyric_text(const char *text){

	float size=0.6f;
	C2D_TextBufClear(g_NotesText);
	C2D_TextParse(&NotesText,g_NotesText,text);
	C2D_TextOptimize(&NotesText);
	C2D_DrawText(&NotesText,C2D_WithColor | C2D_AlignCenter,200,222,0.f,size,size,C2D_Color32(0xFF,0xFF,0xFF,0xFF));
}

void draw_condition_text(float x,float y,const char *text,float *width,float *height){

	float size=0.55f;
	C2D_TextBufClear(g_NotesText);
	C2D_TextParse(&NotesText,g_NotesText,text);
	C2D_TextOptimize(&NotesText);
	C2D_TextGetDimensions(&NotesText,size,size,width,height);
	C2D_DrawText(&NotesText,C2D_WithColor,x,y,0.f,size,size,C2D_Color32f(1,1,1,1.0f));
}

void draw_title(){

	TJA_HEADER_T Header;
	get_tja_header(&Header);
	float width=0,height=0;

	if(Header.subtitle_state!=-1&&Header.subtitle_state!=1)draw_notes_text(TOP_WIDTH-5,20,Header.subtitle,&width,&height);
	draw_notes_text(TOP_WIDTH-5,5,Header.title,&width,&height);
}

void draw_condition(){

	OPTION_T Option;
	get_option(&Option);
	extern char *exam[4][4];
	float width=0,height=0,tx=0;
	C2D_DrawRectSolid(40,144,0,320,76,C2D_Color32f(0,0,0,0.75f));

	for(int j=0;j<4;++j){

		tx=0;
		if(strcmp(exam[j][0],"jb")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_NUM_BAD],&width,&height);
		else if(strcmp(exam[j][0],"jg")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_NUM_NICE],&width,&height);
		else if(strcmp(exam[j][0],"jp")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_NUM_PERFECT],&width,&height);
		else if(strcmp(exam[j][0],"s")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_SCORE],&width,&height);
		else if(strcmp(exam[j][0],"r")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_ROLLCOUNT],&width,&height);
		else if(strcmp(exam[j][0],"h")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_NUM_HIT],&width,&height);
		else if(strcmp(exam[j][0],"c")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_MAXCOMBO],&width,&height);
		else if(strcmp(exam[j][0],"g")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_NUM_GAUGE],&width,&height);
		else if(strcmp(exam[j][0],"jm")== 0)draw_condition_text(50,148+18*j,Text[get_lang()][TEXT_NUM_BOMB],&width,&height);
		else {continue;}
		tx+=width;
		draw_condition_text(50+tx,148+18*j,exam[j][1],&width,&height);
		tx+=width;

		if(strcmp(exam[j][0],"g")== 0){
			draw_condition_text(50+tx,148+18*j,"%",&width,&height);
			tx+=width;
		}
		if(strcmp(exam[j][3],"m")== 0)draw_condition_text(50+tx,148+18*j,Text[get_lang()][TEXT_NUM_UP],&width,&height);
		else if(strcmp(exam[j][3],"l")== 0)draw_condition_text(50+tx,148+18*j,Text[get_lang()][TEXT_NUM_DOWN],&width,&height);
		tx+=width;
		switch(dan_condition(j,j,true)){
		case -1:
			C2D_DrawRectangle(50+tx,162+18*j,0,100*get_conditions(j),4,C2D_Color32(0xFF,0x00,0x00,0x80),C2D_Color32(0x00,0xFF,0x00,0x80),C2D_Color32(0xFF,0x00,0x00,0x80),C2D_Color32(0x00,0xFF,0x00,0x80));
			break;
		case 0:
			C2D_DrawRectSolid(50+tx,162+18*j,0,100*get_conditions(j),4,C2D_Color32(0xFD,0xA1,0xB8,0x80));
			break;
		case 1:
			C2D_DrawRectSolid(50+tx,162+18*j,0,100*get_conditions(j),4,C2D_Color32(0xFF,0xD6,0x00,0x80));
			break;
		}
	}
}
inline void init_notes_structure(){

	for(int i=0,j=Notes.size()-1;i<j;i+=4){
		delete_notes(i);
		delete_notes(i+1);
		delete_notes(i+2);
		delete_notes(i+3);
	}
}

void init_notes(TJA_HEADER_T TJA_Header){

	OPTION_T Option;
	get_option(&Option);

	judgedata.time=0;
	Notes.clear();
	Notes.resize(2048);
	init_notes_structure();
	Notes.resize(64);
	init_roll__notes();
	init_balloon_notes();
	Command.data[0]=0;Command.data[1]=0;Command.data[2]=0;
	Command.knd=0;
	Command.val[0]=0;
	Command.val[1]=0;
	Command.val[2]=0;
	isHBSCROLL=TJA_Header.isHBS;
	isgamemode=TJA_Header.gamemode;
	bpm=TJA_Header.bpm;
	offset=TJA_Header.offset+Option.offset;
	if(offset>0||Option.measure>0)offset=0.0;
	NowBPM=bpm;
	for(int i=0,j=(int)(sizeof(balloon[0])/sizeof(balloon[0][0]));i<j;++i){
		balloon[0][i]=TJA_Header.balloon[0][i];
		balloon[1][i]=TJA_Header.balloon[1][i];
		balloon[2][i]=TJA_Header.balloon[2][i];
		balloon[3][i]=TJA_Header.balloon[3][i];
	}
	NotesNumber=0;
	NotesCount=0;
	NowMeCount=0;
	RollState=0;
	MeasureCount=0;
	MinMeasureCount=((Option.measure>0)?stme:-1);
	MaxMeasureCount=0;
	isNotesLoad=true;
	isJudgeDisp=false;
	JudgeMakeTime=0;
	JudgeDispknd=-1;
	JudgeY=70;
	JudgeRollState=-1;
	//isAuto=true;	//要変更
	BalloonCount[0]=0;
	BalloonCount[1]=0;
	BalloonCount[2]=0;
	BalloonCount[3]=0;
	BalloonBreakCount=0;
	isDendenCH=-1;
	KaDon=0;
	isBalloonBreakDisp=0;
	isPttBorder=false;
	isGOGOTime=false;
	Branch.knd=0;
	Branch.x=0;
	Branch.y=0;
	Branch.course=-1;
	Branch.next=false;
	Branch.wait=false;
	isLevelHold=false;
	PreNotesKnd=0;
	for(int i=0,j=BARLINE_MAX-1;i<j;++i){
		BarLine[i].flag=false;
		BarLine[i].scroll=0;
		BarLine[i].measure=0;
		BarLine[i].create_time=0;
		BarLine[i].isDisp=false;
	}
	id=0;
}
int sign(double A){	//正か負かの判別
	return(A>=0)-(A<0);
}
void newfont(){
	font=C2D_FontLoad("romfs:/gfx/main.bcfnt");
	Notes.reserve(2048);
	Notes.resize(64);
}
void fontfree(){
	C2D_TextBufDelete(g_NotesText);
	C2D_FontFree(font);
	Notes.clear();
	std::vector<NOTES_T>().swap(Notes);
}
