#include "TerminalUI.h"
#include <algorithm>
#include <cwchar>
#include <cmath>
#include <cstring>
#include <vector>
#include <mmsystem.h>

namespace Lost {
namespace {
constexpr COLORREF BG=RGB(3,7,5), PANEL=RGB(7,13,9), PANEL2=RGB(10,19,13);
constexpr COLORREF LINE=RGB(31,53,37), GREEN=RGB(130,230,151), DIM=RGB(160,184,164);
constexpr COLORREF CYAN=RGB(130,199,171), AMBER=RGB(218,177,104), RED=RGB(210,104,101), WHITE=RGB(209,222,211);
void Box(HDC dc, RECT r, COLORREF color) { HBRUSH b=CreateSolidBrush(color);FillRect(dc,&r,b);DeleteObject(b); }
RECT R(int l,int t,int r,int b){return RECT{l,t,r,b};}
void Label(HDC dc,const std::wstring& text,RECT rect,COLORREF color,int size=12,UINT flags=DT_LEFT|DT_TOP|DT_WORDBREAK){
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    HFONT f=CreateFontW(-size,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,FIXED_PITCH|FF_MODERN,L"Consolas");
    HGDIOBJ old=SelectObject(dc,f);DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&rect,flags);SelectObject(dc,old);DeleteObject(f);
}
void Rule(HDC dc,int x,int y,int w,COLORREF color=LINE){Box(dc,R(x,y,x+w,y+1),color);}
void Card(HDC dc,RECT r,const wchar_t* title,const std::wstring& body,COLORREF accent=CYAN){
    Box(dc,r,PANEL);Box(dc,R(r.left,r.top,r.right,r.top+1),LINE);Box(dc,R(r.left,r.top,r.left+1,r.bottom),LINE);Box(dc,R(r.right-1,r.top,r.right,r.bottom),LINE);Box(dc,R(r.left,r.bottom-1,r.right,r.bottom),LINE);
    Label(dc,title,R(r.left+12,r.top+10,r.right-10,r.top+29),accent,11,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    Label(dc,body,R(r.left+12,r.top+34,r.right-12,r.bottom-8),WHITE,11,DT_LEFT|DT_TOP|DT_WORDBREAK);
}
const wchar_t* ViewName(int index){static const wchar_t* names[]={L"system",L"archive",L"personnel",L"incident_log",L"field_notes"};return names[(std::max)(0,(std::min)(4,index))];}
std::vector<BYTE>& HumWave(){
    static std::vector<BYTE> wave=[](){
        constexpr DWORD sampleRate=22050, sampleCount=sampleRate*2, dataBytes=sampleCount*2;
        std::vector<BYTE> bytes(44+dataBytes,0);std::memcpy(bytes.data(),"RIFF",4);DWORD riffSize=static_cast<DWORD>(bytes.size()-8);std::memcpy(bytes.data()+4,&riffSize,4);std::memcpy(bytes.data()+8,"WAVEfmt ",8);DWORD fmtSize=16;std::memcpy(bytes.data()+16,&fmtSize,4);WORD format=1,channels=1,bits=16,blockAlign=2;DWORD rate=sampleRate,byteRate=sampleRate*blockAlign;std::memcpy(bytes.data()+20,&format,2);std::memcpy(bytes.data()+22,&channels,2);std::memcpy(bytes.data()+24,&rate,4);std::memcpy(bytes.data()+28,&byteRate,4);std::memcpy(bytes.data()+32,&blockAlign,2);std::memcpy(bytes.data()+34,&bits,2);std::memcpy(bytes.data()+36,"data",4);std::memcpy(bytes.data()+40,&dataBytes,4);
        for(DWORD i=0;i<sampleCount;++i){const double t=static_cast<double>(i)/sampleRate;const double envelope=.65+.35*std::sin(2.0*3.141592653589793*0.22*t);const double sample=(std::sin(2.0*3.141592653589793*54.0*t)+.22*std::sin(2.0*3.141592653589793*81.0*t))*envelope*185.0;const short value=static_cast<short>(sample);std::memcpy(bytes.data()+44+i*2,&value,2);}return bytes;
    }();return wave;
}
void PlayHum(bool enabled){if(enabled){auto& wave=HumWave();PlaySoundW(reinterpret_cast<LPCWSTR>(wave.data()),nullptr,SND_MEMORY|SND_ASYNC|SND_LOOP|SND_NODEFAULT);}else PlaySoundW(nullptr,nullptr,0);}
}

const std::vector<TerminalUI::File>& TerminalUI::Files(){
    static const std::vector<File> files={
      {L"subject",L"SUBJECT_0341_AMBER.DAT",L"AT LARGE",L"NAME: ALICE AMBER\nDESIGNATION: SUBJECT SX-0341\nPROGRAM: DSYN GENOME DIVISION\n         LINEAGE SPLICE TRIAL, BATCH 3\nSTATUS: AT LARGE\n\nPHYSICAL MARKERS:\n     Feline auricular grafts (functional),\n     retained from the splice trial. The\n     primary visible marker of the failed\n     procedure.\n\nBEHAVIORAL NOTE:\n     Subject compulsively cuts her own hair\n     along rural roadways. Field teams treat\n     recovered locks as the most reliable\n     tracking signal currently available.\n\nVOCAL PROFILE:\n     Trial intended to stabilize subject\n     through structured vocal therapy.\n     Result: an unstable, high-variance\n     singing voice blending Japanese and\n     English phrasing. Effect on nearby\n     recording equipment remains unexplained.\n\nRecord modified: 07/09/2026 03:11\nModifier: UNKNOWN",false},
      {L"research",L"RESEARCH_LOG_0341.TXT",L"6 KB",L"PROJECT: LINEAGE SPLICE TRIAL — BATCH 3\nSUBJECT: SX-0341 (AMBER, A.)\n\nSplice target: feline auditory/sensory genome fragment, intended to sharpen directional hearing for field applications.\n\nIntegration failed at the epidermal/follicular layer. Result: permanent auricular graft (visible cat-ear structure) — NOT the intended outcome.\n\nUnexpected secondary effect: hair and follicle regeneration accelerated far beyond baseline. Subject began cutting it manually, daily, sometimes hourly. We could not determine whether this was compulsion or self-regulation.\n\nVocal therapy (a separate track, folded into the same trial after budget cuts) produced an unintended resonance effect. Under stress, subject's voice destabilizes recording equipment within a 40m radius. Three competing theories. No consensus.\n\nSubject was never informed the splice had failed.\n\nMEMO, undated, unsigned:\n\"She still thinks the ears are temporary.\"",false},
      {L"handler",L"HANDLER_2209.DAT",L"PERSONNEL",L"NAME: K. SUMMERS\nID: DX-2209\nROLE: FIELD HANDLER, SUBJECT 0341 DETAIL\nSTATUS: ACTIVE (CHECK-IN OVERDUE)\n\nASSIGNMENT:\n     Night patrol, HWY 58 corridor,\n     mile markers 110–124.\n\nNOTES:\n     Handler requested reassignment twice.\n     Both requests denied — \"handler\n     familiarity with subject behavior\n     is not replaceable.\"\n\nRecord modified: 07/09/2026 03:11\nModifier: UNKNOWN",false},
      {L"roster",L"FIELD_TEAM_ROSTER.DAT",L"3 KB",L"ID        NAME          ROLE\nDX-1187   R. Okafor     Lead Geneticist\nDX-2209   K. Summers    Field Handler\nDX-0905   M. Tran       Containment (reassigned)\n\nCOMMENT (M. TRAN):\n\"I filed for transfer the week the ears stopped being the strange part.\"",false},
      {L"map",L"HWY58_SIGHTINGS.MAP",L"814 KB",L"[ ROUTE MAP // HWY 58 CORRIDOR ]\n\n MM108 ─────MM112─────MM118─────MM124\n    │           │      !           │\n    │       (silo)      ?           │\n    └────────────────field──────────┘\n                     DSYN OUTPOST 7\n\nNOTE: Mile marker 118 accounts for 11\nof the last 14 confirmed sightings.\nShoulder gravel at that marker has\ntested positive for follicle matter\non every visit since June.",false},
      {L"incident14",L"INCIDENT_014.LOG",L"14 KB",L"22:41 — ROADSIDE CAM 14, MOTION\n22:44 — CB CHATTER, CHANNEL 19, UNVERIFIED\n23:02 — HAIR SAMPLE RECOVERED, MM118\n23:05 — SAMPLE MATCHES SX-0341\n\nHANDLER COMMENT:\n\"Nobody was supposed to be out there. She used to like this stretch of road. I don't know why I wrote that.\"\n\nFOLLOW-UP: Pending.",false},
      {L"incident19",L"INCIDENT_019.LOG",L"9 KB",L"DATE: 05/09/2026\nSUBJECT: DASHCAM AUDIO ANOMALY\n\nHighway patrol dashcam near MM118 recorded 40 seconds of vocal audio not present in the original file.\n\nThe voice shifts between English and Japanese phrasing mid-line. Pitch is unstable — audio engineers could not isolate a single fundamental frequency.\n\nAll three nearby roadside cameras lost signal for the same 40 seconds.",false},
      {L"audio",L"VOCAL_SAMPLE_09.WAV — TRANSCRIPT",L"7 KB",L"[00:00] static\n[00:03] humming, off-key, drifting between two melodies\n[00:09] unknown voice: \"...still cutting it wrong.\"\n[00:13] laughter, unclear if human\n[00:15] unknown voice, Japanese phrasing, untranslated\n[00:19] silence\n[00:21] unknown voice: \"tell K. I kept the ends this time.\"\n[00:26] static\n\nAUTOMATED ANALYSIS:\nVoiceprint partial match: SX-0341 (AMBER, A.)\nConfidence: 71%\nResult: INCONCLUSIVE",false},
      {L"exception",L"SYSTEM_EXCEPTION.LOG",L"UNHANDLED",L"dsyn.core.exception.SubjectNotContainedException:\nSX-0341 breached soft containment boundary\n\n    at dsyn.core.containment.Boundary.verify(Boundary.java:58)\n    at dsyn.core.registry.SubjectRegistry.load(SubjectRegistry.java:341)\n    at dsyn.core.audio.VocalResonanceMonitor.onAnomaly(VocalResonanceMonitor.java:118)\n    at dsyn.field.HandlerService.checkIn(HandlerService.java:2209)\n    ... 6 more\n\nCaused by: dsyn.core.audio.ResonanceOverflowException:\n    signal amplitude exceeded monitored range\n    at dsyn.core.audio.VocalResonanceMonitor.sample(VocalResonanceMonitor.java:341)\n    ... 3 more\n\n[process did not terminate — restarted automatically]",false},
      {L"deleted",L"DELETED_0341B.BAK",L"RECOVERED",L"RECOVERY STATUS: PARTIAL\n\nHEADER:\n      FILE CREATED: 03/09/2026\n      ORIGINAL OWNER: SX-0341\n      LAST EDIT: 08/09/2026 02:59\n\nCONTENT PREVIEW:\n\"IF YOU'RE READING THIS, K.,\nSTOP LEAVING THE SCISSORS BY THE MARKER.\n\nI ALWAYS FIND THEM ANYWAY.\"\n\n[REST OF FILE CORRUPTED]",false},
      {L"bayresearch",L"RESEARCH_LOG_OBSERVATION.TXT",L"LOCKED",L"OBSERVATION BAY — REMOTE MONITORING\n\n[entries condensed]\n\n\"She stopped reacting to the glass around week three. Not fear, not curiosity — like she'd already catalogued us and moved on.\"\n\n\"Recommend discontinuing remote observation. It no longer reads as one-directional.\"\n\n— R. OKAFOR",true},
      {L"bayphoto",L"PHOTO_SCAN_0341_TEAM.IMG",L"LOCKED",L"METADATA:\n  SCANNED: 09/09/2026 03:14\n  SOURCE: physical print, observation bay corkboard\n\nFour handlers pose in front of Containment Room 7. A fifth space beside K. Summers has been scratched through with a coin edge, scored down to the paper backing.\n\nHandwriting on reverse (partial, photographed):\n\"...never on this list. Don't let them tell you otherwise.\"",true},
      {L"baycase",L"SPECIMEN_CASE_0341.LOG",L"LOCKED",L"CHAIN OF CUSTODY\n\nCONTENTS: hair + synthetic fiber, mixed\nCOLLECTED: HWY 58, mile marker 118\nSEALED: by K. SUMMERS\nLOGGED: three weeks AFTER subject file marked CLOSED\n\nLAB NOTE: fiber does not match any material in the facility inventory. Flagged for retest. Retest never scheduled.",true}
    };
    return files;
}

void TerminalUI::Open(){open_=true;stage_=Stage::LoginBoot;view_=View::System;passcode_.clear();statusMessage_.clear();bootLines_=0;selectedFile_=0;modalFile_=-1;audioEnabled_=false;PlayHum(false);openedAt_=stageAt_=GetTickCount64();}
void TerminalUI::Close(){PlayHum(false);audioEnabled_=false;open_=false;stage_=Stage::Closed;modalFile_=-1;}
void TerminalUI::SetAmbientAudio(bool enabled){audioEnabled_=enabled;PlayHum(enabled);}
bool TerminalUI::Tick(){
    if(!open_)return false;const ULONGLONG now=GetTickCount64();bool changed=false;
    if(stage_==Stage::LoginBoot){int next=static_cast<int>((now-openedAt_)/460);if(next!=bootLines_){bootLines_=(std::min)(next,7);changed=true;}if(bootLines_>=7){stage_=Stage::Login;changed=true;}}
    else if(stage_==Stage::Granted&&now-stageAt_>=900){stage_=Stage::Bios;stageAt_=now;changed=true;}
    else if(stage_==Stage::Bios&&now-stageAt_>=1900){stage_=Stage::Desktop;statusMessage_.clear();SetAmbientAudio(true);changed=true;}
    else if(!statusMessage_.empty()&&now-stageAt_>2200){statusMessage_.clear();changed=true;}
    if(stage_==Stage::Desktop){SYSTEMTIME st{};GetLocalTime(&st);const DWORD second=st.wHour*3600+st.wMinute*60+st.wSecond;if(second!=lastClockSecond_){lastClockSecond_=second;changed=true;}}
    return changed;
}
bool TerminalUI::SetUnlocks(const bool unlocked[3]){bool changed=false;for(int i=0;i<3;++i){if(unlockedBay_[i]!=unlocked[i])changed=true;unlockedBay_[i]=unlocked[i];}return changed;}
void TerminalUI::Login(){
    if(passcode_==L"0341"){stage_=Stage::Granted;stageAt_=GetTickCount64();statusMessage_.clear();}
    else{passcode_.clear();statusMessage_=L"ACCESS DENIED — CREDENTIAL NOT RECOGNIZED";stageAt_=GetTickCount64();}
}
void TerminalUI::HandleChar(wchar_t value){if(!open_||stage_!=Stage::Login||value< L'0'||value>L'9')return;if(passcode_.size()<8)passcode_.push_back(value);}
void TerminalUI::SelectView(int index){view_=static_cast<View>((index%5+5)%5);selectedFile_=0;}
void TerminalUI::OpenFile(int index){const auto& files=Files();if(index<0||index>=static_cast<int>(files.size()))return;selectedFile_=index;const bool unlocked=index>=10&&index<=12&&unlockedBay_[index-10];if(files[index].locked&&!unlocked){statusMessage_=L"ACCESS DENIED — FILE NOT YET LOCATED IN THE FACILITY";stageAt_=GetTickCount64();return;}modalFile_=index;modalScroll_=0;}
void TerminalUI::CloseFile(){modalFile_=-1;modalScroll_=0;}
bool TerminalUI::HandleKey(WPARAM key){
    if(!open_)return false;
    if(stage_==Stage::Login&&key==VK_RETURN){Login();return true;}
    if(key==VK_ESCAPE){if(modalFile_>=0)CloseFile();else Close();return true;}
    if(key==VK_BACK&&stage_==Stage::Login){if(!passcode_.empty())passcode_.pop_back();return true;}
    if(key=='M'&&stage_==Stage::Desktop){SetAmbientAudio(!audioEnabled_);return true;}
    if(stage_!=Stage::Desktop)return true;
    if(modalFile_>=0){if(key==VK_RETURN||key==VK_BACK){CloseFile();return true;}if(key==VK_UP){modalScroll_=(std::max)(0,modalScroll_-1);return true;}if(key==VK_DOWN){++modalScroll_;return true;}return true;}
    if(key>='1'&&key<='5'){SelectView(static_cast<int>(key-'1'));return true;}
    if(key==VK_LEFT){SelectView(static_cast<int>(view_)-1);return true;}
    if(key==VK_RIGHT){SelectView(static_cast<int>(view_)+1);return true;}
    if(view_==View::Archive){if(key==VK_UP)selectedFile_=(selectedFile_+static_cast<int>(Files().size())-1)%static_cast<int>(Files().size());else if(key==VK_DOWN)selectedFile_=(selectedFile_+1)%static_cast<int>(Files().size());else if(key==VK_RETURN)OpenFile(selectedFile_);return true;}
    return true;
}
void TerminalUI::HandleClick(int x,int y,int width,int height){
    if(!open_)return;
    const int left=20,top=14,frameW=width-40,frameH=height-28,barY=top+44;
    if(stage_!=Stage::Desktop){if(x>width-235&&x<width-120&&y<top+44)Close();return;}
    if(modalFile_>=0){const int mw=(std::min)(760,width-80),mh=(std::min)(500,height-80),ml=(width-mw)/2,mt=(height-mh)/2;if(x<ml||x>ml+mw||y<mt||y>mt+mh||(y<mt+52&&x>ml+mw-165))CloseFile();return;}
    if(x>width-235&&x<width-120&&y<top+44){Close();return;}
    const int sidebarX=left+12,navTop=barY+68;
    if(x>=sidebarX&&x<left+220){int i=(y-(barY+106))/42;if(i>=0&&i<5)SelectView(i);return;}
    if(view_==View::Archive){const int row=(y-(barY+66))/37;if(row>=0&&row<static_cast<int>(Files().size()))OpenFile(row);}
    else if(view_==View::System){const int row=(y-(barY+328))/35;static const int quick[]={0,2,5,7};if(row>=0&&row<4)OpenFile(quick[row]);}
}

void TerminalUI::DrawLogin(HDC dc,RECT a)const{
    Box(dc,a,RGB(3,8,5));const int x=a.left+72,y=a.top+95;
    Label(dc,L"DSYN CORPORATION — SUBJECT REGISTRY NETWORK",R(x,y,x+750,y+22),DIM,13,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    static const wchar_t* lines[]={L"establishing secure uplink...",L"uplink established // node 7-ALPHA",L"loading subject registry...",L"1 record flagged for review — SX-0341",L"",L"awaiting credentials",L""};
    const int shown=(stage_==Stage::LoginBoot)?bootLines_:7;
    for(int i=0;i<shown&&i<7;++i)Label(dc,lines[i],R(x,y+42+i*25,x+800,y+64+i*25),i==1||i==3?GREEN:DIM,12,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    if(stage_==Stage::Login){
        Label(dc,L"passcode:",R(x,y+42+7*25+14,x+125,y+42+7*25+38),AMBER,12,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        std::wstring mask(passcode_.size(),L'•');Label(dc,mask+L"_",R(x+130,y+42+7*25+14,x+400,y+42+7*25+38),GREEN,14,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        Label(dc,L"ENTER PASSCODE  /  4 DIGITS",R(x,y+42+7*25+50,x+520,y+42+7*25+70),DIM,10,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }
    if(stage_==Stage::Granted)Label(dc,L">> ACCESS GRANTED",R(x,y+255,x+500,y+285),GREEN,14,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    if(stage_==Stage::Bios){static const wchar_t* bios[]={L"DSYN BIOS 6.2.0",L"Checking memory ................... OK",L"Checking local storage ............. OK",L"Initializing runtime (JVM 17) ...... OK",L"Loading subject registry ........... OK",L"Loading field reports ............... OK",L"Verifying access clearance .......... OK",L"WARNING: SUBJECT SX-0341 LOCATION UNCONFIRMED."};for(int i=0;i<8;++i)Label(dc,bios[i],R(x,y+28+i*25,x+700,y+50+i*25),i==7?AMBER:GREEN,12,DT_LEFT|DT_VCENTER|DT_SINGLELINE);}
    if(!statusMessage_.empty())Label(dc,statusMessage_,R(x,y+350,x+760,y+375),RED,12,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
}

void TerminalUI::DrawView(HDC dc,RECT a)const{
    Box(dc,a,RGB(5,10,7));const int x=a.left+18,y=a.top+18,w=a.right-a.left-36;
    const int viewIndex=static_cast<int>(view_);const wchar_t* heading[]={L"SYSTEM OVERVIEW",L"ARCHIVE",L"PERSONNEL",L"INCIDENT LOG",L"FIELD NOTES"};const wchar_t* subtitle[]={L"TERMINAL READY",L"18,402 ITEMS",L"INTERNAL DATABASE",L"HWY 58 CORRIDOR — LAST 72H",L"LOCAL ONLY — K. SUMMERS"};
    Label(dc,heading[viewIndex],R(x,y,x+w-280,y+28),WHITE,17,DT_LEFT|DT_VCENTER|DT_SINGLELINE);Label(dc,subtitle[viewIndex],R(x+w-280,y,x+w,y+26),DIM,10,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);Rule(dc,x,y+36,w);
    if(view_==View::System){
        const int gap=10,cw=(w-gap)/2,ch=86,cy=y+48;
        Card(dc,R(x,cy,x+cw,cy+ch),L"SUBJECT STATUS",L"Designation: SX-0341\nContainment: BREACHED\nLast confirmed contact: 34 days ago",RED);
        Card(dc,R(x+cw+gap,cy,x+w,cy+ch),L"LAST ACCESS",L"08/09/2026 — 23:14:07\nUser: K. SUMMERS\nDevice: MOBILE UNIT 7");
        Card(dc,R(x,cy+ch+gap,x+cw,cy+2*ch+gap),L"ALERT",L"Hair samples matching SX-0341 recovered at mile marker 118 four times this month.",RED);
        Card(dc,R(x+cw+gap,cy+ch+gap,x+w,cy+2*ch+gap),L"ARCHIVE",L"742 GB TOTAL\n391 GB USED\nFILES: 18,402");
        const int ny=cy+2*ch+gap+10;Box(dc,R(x,ny,x+w,ny+38),RGB(25,20,9));Label(dc,L"NOTICE // DSYN LOCAL REGISTRY — FICTIONAL IN-UNIVERSE RECORDS",R(x+10,ny+2,x+w-10,ny+36),AMBER,10,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        Label(dc,L"QUICK ACCESS",R(x,ny+47,x+w,ny+68),CYAN,11,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        static const int quick[]={0,2,5,7};for(int i=0;i<4;++i){const auto& f=Files()[quick[i]];const int ry=ny+72+i*35;Box(dc,R(x,ry,x+w,ry+31),PANEL);Box(dc,R(x,ry,x+2,ry+31),i==0?RED:LINE);Label(dc,f.title,R(x+12,ry,x+w-120,ry+31),WHITE,11,DT_LEFT|DT_VCENTER|DT_SINGLELINE);Label(dc,f.tag,R(x+w-115,ry,x+w-10,ry+31),i==0?RED:DIM,9,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);}
    }else if(view_==View::Archive){
        const int listY=y+50;const auto& files=Files();
        for(int i=0;i<static_cast<int>(files.size());++i){const int ry=listY+i*37;RECT row=R(x,ry,x+w,ry+32);Box(dc,row,i==selectedFile_?RGB(12,30,18):PANEL);if(i==selectedFile_)Box(dc,R(x,ry,x+3,ry+32),GREEN);Label(dc,files[i].title,R(x+12,ry,x+w-130,ry+32),i==selectedFile_?GREEN:WHITE,11,DT_LEFT|DT_VCENTER|DT_SINGLELINE);const bool unlocked=i>=10&&i<=12&&unlockedBay_[i-10];Label(dc,unlocked?L"NEW":files[i].tag,R(x+w-125,ry,x+w-10,ry+32),files[i].locked&&!unlocked?RED:DIM,9,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);}
        Label(dc,L"ARROWS SELECT  /  ENTER OPEN  /  LOCKED RECORDS REQUIRE A FACILITY FIND",R(x,y+a.bottom-a.top-28,x+w,y+a.bottom-a.top-8),DIM,9,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }else if(view_==View::Personnel){
        const wchar_t* heads[]={L"ID",L"NAME",L"ROLE",L"STATUS"};const int widths[]={100,180,270,w-550};int cx=x;for(int i=0;i<4;++i){Box(dc,R(cx,y+52,cx+widths[i],y+84),RGB(7,16,10));Label(dc,heads[i],R(cx+8,y+52,cx+widths[i]-4,y+84),CYAN,10,DT_LEFT|DT_VCENTER|DT_SINGLELINE);cx+=widths[i];}
        static const wchar_t* rows[4][4]={{L"DX-1187",L"R. Okafor",L"Lead Geneticist",L"ACTIVE"},{L"DX-2209",L"K. Summers",L"Field Handler",L"CHECK-IN OVERDUE"},{L"DX-0905",L"M. Tran",L"Containment",L"TRANSFERRED"},{L"SX-0341",L"Alice Amber",L"Splice Trial Subject",L"AT LARGE"}};
        for(int r=0;r<4;++r){cx=x;for(int c=0;c<4;++c){Box(dc,R(cx,y+84+r*42,cx+widths[c],y+126+r*42),PANEL);Label(dc,rows[r][c],R(cx+8,y+84+r*42,cx+widths[c]-4,y+126+r*42),c==3&&r==3?RED:c==3&&r==1?AMBER:WHITE,10,DT_LEFT|DT_VCENTER|DT_SINGLELINE);cx+=widths[c];}}
        Box(dc,R(x,y+280,x+w,y+338),RGB(25,20,9));Label(dc,L"RESTRICTED // Personnel records may not be copied outside the local network. Record SX-0341 remains active despite the closure request filed 07/09.",R(x+12,y+288,x+w-12,y+330),AMBER,11,DT_LEFT|DT_VCENTER|DT_WORDBREAK);
    }else if(view_==View::IncidentLog){
        static const wchar_t* logs[]={L"[22:41] ROADSIDE CAM 14 // MOTION DETECTED\nMile marker 118 registered movement on a shoulder marked EMPTY since June.",L"[22:44] CB CHANNEL 19 // UNVERIFIED CHATTER\nMultiple truckers report ‘a song coming from nowhere’ along the same stretch.",L"[23:02] FIELD REPORT // SAMPLE RECOVERED\nHair sample collected at MM118. Follicle match: SX-0341.",L"[23:56] ACCESS // UNKNOWN\nAn archived subject file was opened using credentials belonging to a handler who resigned six months ago.",L"[01:12] DASHCAM AUDIO // ANOMALY\nHighway patrol audio contains 40 seconds of a voice singing in alternating Japanese and English phrasing.",L"[03:30] SYSTEM // FILE RESTORED\nDELETED_0341B.BAK was recovered automatically. Original owner: SX-0341.",L"[—/09] HANDLER CHECK-IN MISSED — DX-2209\nK. Summers did not report after night patrol along HWY 58. No exit logged through any registered checkpoint.",L"[+9d] VEHICLE RECOVERED — MM118\nFound parked with the engine idling. Dash radio still playing static hum. Handler not located.",L"[SYSTEM] STATUS CHANGE — SX-0341\nRecord updated to AT LARGE. Change was not initiated by any logged-in user."};
        for(int i=0;i<9;++i){int ry=y+47+i*48;Box(dc,R(x,ry,x+2,ry+39),i>=6?RED:LINE);Label(dc,logs[i],R(x+13,ry,x+w,ry+41),i>=6?RED:GREEN,10,DT_LEFT|DT_TOP|DT_WORDBREAK);}
    }else{
        static const wchar_t* notes[]={L"Found another lock of hair zip-tied to the mile marker sign. Same copper-blonde as the file photo. She's not hiding it anymore.",L"Someone re-uploaded the containment footage. In this version she's looking straight at the camera. She wasn't looking at the camera before.",L"Dispatch logged my badge out on HWY 58 at 2am while I was still sitting at my desk. Drove out anyway. Nothing at the marker. But the radio picked up three bars of a melody — half static, half voice — before it cut out."};
        int heights[]={92,92,120};int yy=y+50;for(int i=0;i<3;++i){Card(dc,R(x,yy,x+w,yy+heights[i]),i==0?L"14/08/2026":i==1?L"28/08/2026":L"05/09/2026",notes[i]);yy+=heights[i]+10;}
        Box(dc,R(x,yy,x+w,yy+38),RGB(25,20,9));Label(dc,L"REMINDER: Do not report the HWY 58 anomalies until Dr. Okafor reviews the vocal sample.",R(x+12,yy,x+w-12,yy+38),AMBER,10,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }
}

void TerminalUI::DrawFileModal(HDC dc,int width,int height)const{
    if(modalFile_<0)return;const int mw=(std::min)(760,width-80),mh=(std::min)(500,height-80),l=(width-mw)/2,t=(height-mh)/2;Box(dc,R(0,0,width,height),RGB(1,3,2));Box(dc,R(l,t,l+mw,t+mh),PANEL);Box(dc,R(l,t,l+mw,t+2),GREEN);Box(dc,R(l,t+50,l+mw,t+51),LINE);
    const auto& f=Files()[modalFile_];Label(dc,f.title,R(l+22,t+12,l+mw-170,t+42),GREEN,13,DT_LEFT|DT_VCENTER|DT_SINGLELINE);Label(dc,L"[ ESC ] CLOSE",R(l+mw-155,t+12,l+mw-20,t+42),AMBER,10,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    RECT body=R(l+24,t+65,l+mw-24,t+mh-48);const int lineHeight=17,maxChars=(body.right-body.left)/7;std::vector<std::wstring> lines;const wchar_t* p=f.body;while(true){const wchar_t* end=wcschr(p,L'\n');int len=end?static_cast<int>(end-p):static_cast<int>(wcslen(p));if(len==0)lines.emplace_back();while(len>0){int take=(std::min)(len,maxChars);if(take<len){int split=take;while(split>0&&p[split]!=L' ')--split;if(split>0)take=split;}lines.emplace_back(p,take);p+=take;len-=take;while(len>0&&*p==L' '){++p;--len;}}if(!end)break;p=end+1;}
    const int visible=(body.bottom-body.top)/lineHeight;for(int line=modalScroll_,drawn=0;line<static_cast<int>(lines.size())&&drawn<visible;++line,++drawn)Label(dc,lines[line],R(body.left,body.top+drawn*lineHeight,body.right,body.top+(drawn+1)*lineHeight),WHITE,11,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    Label(dc,L"UP / DOWN SCROLL",R(l+20,t+mh-35,l+mw-20,t+mh-10),DIM,9,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
}

void TerminalUI::Paint(HDC dc,int width,int height)const{
    if(!open_)return;Box(dc,R(0,0,width,height),BG);const int x=18,y=12,w=width-36,h=height-24;
    Box(dc,R(x,y,x+w,y+h),RGB(2,5,3));Box(dc,R(x,y,x+w,y+1),LINE);Box(dc,R(x,y+h-1,x+w,y+h),LINE);Box(dc,R(x,y,x+1,y+h),LINE);Box(dc,R(x+w-1,y,x+w,y+h),LINE);
    const int top=y+1;Box(dc,R(x+1,top,x+w-1,top+42),PANEL2);
    Label(dc,L"[●] [●] [●]  dsyn@registry: /"+std::wstring(stage_==Stage::Desktop?ViewName(static_cast<int>(view_)):L"login"),R(x+14,top+2,x+470,top+40),DIM,11,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    std::wstring status=L"SIGNAL: STABLE    AUDIO: ";status+=audioEnabled_?L"ON":L"OFF";status+=L"    ← EXIT";
    Label(dc,status,R(x+w-500,top+2,x+w-125,top+40),AMBER,10,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    SYSTEMTIME st{};GetLocalTime(&st);wchar_t clock[16]{};swprintf_s(clock,L"%02u:%02u:%02u",st.wHour,st.wMinute,st.wSecond);
    Label(dc,clock,R(x+w-115,top+2,x+w-14,top+40),GREEN,11,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    Rule(dc,x+1,top+42,w-2,LINE);
    RECT page=R(x+1,top+43,x+w-1,y+h-1);
    if(stage_!=Stage::Desktop)DrawLogin(dc,page);
    else{
        const int side=212;Box(dc,R(page.left,page.top,page.left+side,page.bottom),RGB(5,9,7));Rule(dc,page.left+side,page.top,1,LINE);
        Label(dc,L"CURRENT USER",R(page.left+14,page.top+15,page.left+side-12,page.top+34),DIM,9,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        Label(dc,L"K. SUMMERS",R(page.left+14,page.top+38,page.left+side-12,page.top+62),GREEN,15,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        Label(dc,L"ID: DX-2209",R(page.left+14,page.top+64,page.left+side-12,page.top+82),DIM,9,DT_LEFT|DT_VCENTER|DT_SINGLELINE);Rule(dc,page.left+12,page.top+92,side-24);
        static const wchar_t* nav[]={L"$  system",L"$  archive",L"$  personnel",L"$  incident_log",L"$  field_notes"};
        for(int i=0;i<5;++i){int ny=page.top+108+i*42;Box(dc,R(page.left+10,ny,page.left+side-10,ny+36),static_cast<int>(view_)==i?RGB(10,25,14):RGB(5,9,7));if(static_cast<int>(view_)==i)Box(dc,R(page.left+10,ny,page.left+12,ny+36),GREEN);Label(dc,nav[i],R(page.left+22,ny,page.left+side-16,ny+36),static_cast<int>(view_)==i?GREEN:DIM,11,DT_LEFT|DT_VCENTER|DT_SINGLELINE);}
        Label(dc,L"DSYN OS v6.2.0\nLOCAL NETWORK: OFFLINE\nENCRYPTION: AES-256",R(page.left+12,page.bottom-72,page.left+side-10,page.bottom-12),DIM,9,DT_LEFT|DT_TOP|DT_WORDBREAK);
        DrawView(dc,R(page.left+side+1,page.top,page.right,page.bottom));
        if(!statusMessage_.empty())Label(dc,statusMessage_,R(page.left+side+25,page.bottom-30,page.right-20,page.bottom-10),RED,10,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
        if(modalFile_>=0)DrawFileModal(dc,width,height);
    }
    if(stage_==Stage::Desktop){
        Label(dc,L"1–5 NAVIGATE   ←/→ CHANGE SECTION   ↑/↓ SELECT   ENTER OPEN   ESC BACK",R(x+14,y+h-19,x+w-14,y+h-3),DIM,9,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }
}
}
