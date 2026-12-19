// Native setup UI. All positions are in 96-DPI client units.
#define BG RGB(245,247,251)
#define INK RGB(28,40,65)
#define MUTED RGB(83,99,123)
#define EDGE RGB(203,212,228)
#define NAVY RGB(23,33,56)
#define PANEL RGB(29,41,65)
#define WHITE RGB(255,255,255)
#define WIDE 900
#define HIGH 582
static HWND lang,copyBtn;
static HBRUSH surface,consoleBg;
static int stage,failed;
static HFONT bold;
static void place(HWND w,int x,int y,int a,int b){MoveWindow(w,S(x),S(y),S(a),S(b),TRUE);}
static void layout(void){
    SendMessageW(lang,CB_SETITEMHEIGHT,-1,S(26)); SendMessageW(lang,CB_SETITEMHEIGHT,0,S(26)); place(lang,694,26,180,260);
    for(int i=0;i<NF;i++){
        int y=138+i*60;
        place(h_label[i],28,y,434,20);
        place(h_edit[i],38,y+27,326,21);
        place(h_browse[i],382,y+20,84,34);
    }
    place(h_keep,28,440,438,22);
    place(copyBtn,778,110,82,28);
    place(h_log,507,160,352,310);
    place(h_status,28,520,506,38);
    place(h_open,546,518,163,42);
    place(h_start,720,518,154,42);
    InvalidateRect(hwnd,NULL,TRUE);
}
static void set_fonts(void){
    HFONT old[]={f_ui,f_title,f_small,f_mono,bold};
    f_ui=make_font(10,FW_NORMAL,L"Segoe UI");
    f_title=make_font(20,FW_SEMIBOLD,L"Segoe UI");
    f_small=make_font(9,FW_NORMAL,L"Segoe UI");
    f_mono=make_font(9,FW_NORMAL,L"Consolas");
    bold=make_font(10,FW_SEMIBOLD,L"Segoe UI");
    for(HWND w=GetWindow(hwnd,GW_CHILD);w;w=GetWindow(w,GW_HWNDNEXT)){
        HFONT f=w==h_log?f_mono:w==h_start||w==h_status?bold:w==h_keep?f_small:f_ui;
        SendMessageW(w,WM_SETFONT,(WPARAM)f,TRUE);
    }
    for(int i=0;i<NF;i++) SendMessageW(h_label[i],WM_SETFONT,(WPARAM)f_small,TRUE);
    for(int i=0;i<5;i++) if(old[i])DeleteObject(old[i]);
}
static void refresh_status(void){
    wchar_t msg[180];
    if(running && stage>0 && stage<=7){
        swprintf(msg,180,L"%d / 7    %ls",stage,T->steps[stage-1]); SetWindowTextW(h_status,msg);
    }else SetWindowTextW(h_status,finished_ok?T->done:running?T->running:failed?T->failed:T->ready);
    InvalidateRect(hwnd,NULL,FALSE);
}
static void apply_texts(void){
    for(int i=0;i<NF;i++){
        SetWindowTextW(h_label[i],T->label[i]);
        SetWindowTextW(h_browse[i],T->browse);
        SendMessageW(h_edit[i],EM_SETCUEBANNER,FALSE,(LPARAM)(i==F_LIC?L"work.bin  /  *.rif":i==F_PUP?L"*.PUP":L""));
    }
    SetWindowTextW(h_keep,T->keep);
    SetWindowTextW(h_open,T->open);
    SetWindowTextW(copyBtn,T->copy);
    SetWindowTextW(h_start,finished_ok?T->play:T->start);
    if(!running && !failed && !finished_ok && !stage && GetWindowTextLengthW(h_log)<100)SetWindowTextW(h_log,T->idle);
    refresh_status();
}
static void box(HDC d,int x,int y,int w,int h,int radius,COLORREF fill,COLORREF edge){
    HBRUSH b=CreateSolidBrush(fill);HPEN p=CreatePen(PS_SOLID,1,edge);
    HGDIOBJ ob=SelectObject(d,b),op=SelectObject(d,p);
    RoundRect(d,S(x),S(y),S(x+w),S(y+h),S(radius),S(radius));
    SelectObject(d,ob);SelectObject(d,op);DeleteObject(b);DeleteObject(p);
}
static void tri(HDC d,int x,int y,int a,int b,int c,int e,COLORREF color){
    POINT t[]={{S(x),S(y)},{S(a),S(b)},{S(c),S(e)}};
    HBRUSH br=CreateSolidBrush(color);HGDIOBJ ob=SelectObject(d,br),op=SelectObject(d,GetStockObject(NULL_PEN));
    Polygon(d,t,3);SelectObject(d,ob);SelectObject(d,op);DeleteObject(br);
}
static void caption(HDC d,int x,int y,int w,int h,HFONT f,COLORREF ink,const wchar_t *s,UINT align){
    RECT r={S(x),S(y),S(x+w),S(y+h)};
    HGDIOBJ prev=SelectObject(d,f);SetBkMode(d,TRANSPARENT);SetTextColor(d,ink);
    DrawTextW(d,s,-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);SelectObject(d,prev);
}
static void paint(HDC d){
    RECT r;GetClientRect(hwnd,&r); FillRect(d,&r,surface);
    box(d,0,0,WIDE,84,0,NAVY,NAVY);
    tri(d,505,84,595,0,688,0,RGB(35,49,77));
    tri(d,557,84,684,0,623,84,RGB(45,61,91));
    tri(d,511,84,614,0,621,0,BRIGHT);
    // Faceted emblem
    tri(d,26,39,48,15,47,40,BRIGHT);
    tri(d,48,15,70,39,47,40,WHITE);
    tri(d,26,39,47,40,48,68,ACCENT);
    tri(d,47,40,70,39,48,68,BRIGHT);
    caption(d,88,11,475,37,f_title,WHITE,SETUP_TITLE,0);
    caption(d,90,48,360,21,f_small,RGB(193,209,230),L"Project Nativ " NATIV_VERSION L"     /     " TITLE_ID L"     /     " REGION L"     /     60 FPS",0);
    caption(d,560,24,120,34,f_ui,WHITE,T->language,DT_RIGHT);
    caption(d,28,98,420,28,bold,ACCENT,T->files,0);
    for(int i=0;i<NF;i++){
        box(d,28,158+i*60,346,34,10,WHITE,GetFocus()==h_edit[i]?ACCENT:EDGE);
    }
    box(d,490,102,384,386,18,PANEL,PANEL);
    caption(d,506,110,34,28,f_mono,BRIGHT,L">_",0);
    caption(d,536,110,230,28,bold,WHITE,T->log,0);
    box(d,506,146,352,1,0,RGB(58,73,99),RGB(58,73,99));
    for(int i=0;i<7;i++){
        COLORREF col=finished_ok||i<stage-1?ACCENT:i==stage-1?(failed?RGB(189,48,70):BRIGHT):EDGE;
        box(d,28+i*122,502,114,4,4,col,col);
    }
}
static void draw_button(DRAWITEMSTRUCT *a){
    HDC d=a->hDC;int id=a->CtlID;BOOL primary=id==ID_START,copy=id==ID_COPY;
    BOOL down=a->itemState&ODS_SELECTED,disabled=a->itemState&ODS_DISABLED;
    COLORREF bg=disabled?EDGE:down?(primary?NAVY:RGB(215,227,240)):primary?ACCENT:copy?RGB(49,65,94):WHITE;
    COLORREF fg=disabled?MUTED:primary||(copy&&!down)?WHITE:INK;
    wchar_t s[120];GetWindowTextW(a->hwndItem,s,120);
    FillRect(d,&a->rcItem,copy?consoleBg:surface);
    int w=MulDiv(a->rcItem.right,96,dpi),h=MulDiv(a->rcItem.bottom,96,dpi);
    box(d,0,0,w,h,12,bg,primary||copy?bg:EDGE);
    caption(d,0,0,w,h,primary?bold:f_small,fg,s,DT_CENTER);
    if(a->itemState&ODS_FOCUS){RECT r=a->rcItem;InflateRect(&r,-4,-4);DrawFocusRect(d,&r);}
}
static void copy_log(void){
    DWORD a,b;SendMessageW(h_log,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
    SendMessageW(h_log,EM_SETSEL,0,-1);SendMessageW(h_log,WM_COPY,0,0);
    SendMessageW(h_log,EM_SETSEL,a,b);
    SetWindowTextW(copyBtn,T->copied);SetTimer(hwnd,42,1400,NULL);
}

static void draw_language(DRAWITEMSTRUCT *a){
    int i=(int)a->itemID;
    if(i<0||i>=LANGS)i=(int)(T-languages);
    BOOL hi=(a->itemState&ODS_SELECTED)&&!(a->itemState&ODS_COMBOBOXEDIT);
    HDC dc=a->hDC;RECT r=a->rcItem;
    FillRect(dc,&r,hi?GetSysColorBrush(COLOR_HIGHLIGHT):GetStockObject(WHITE_BRUSH));
    r.left+=S(8);
    HFONT prev=SelectObject(dc,f_ui);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,hi?GetSysColor(COLOR_HIGHLIGHTTEXT):INK);
    DrawTextW(dc,languages[i].name,-1,&r,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(dc,prev);
    if(a->itemState&ODS_FOCUS)DrawFocusRect(dc,&a->rcItem);
}
static UINT fit_dpi(UINT requested,HMONITOR mon){
    MONITORINFO m={.cbSize=sizeof m};
    if(!GetMonitorInfoW(mon,&m))return requested;
    int maxX=(m.rcWork.right-m.rcWork.left-MulDiv(32,requested,96))*96/WIDE;
    int maxY=(m.rcWork.bottom-m.rcWork.top-MulDiv(48,requested,96))*96/HIGH;
    return (UINT)max(72,min((int)requested,min(maxX,maxY)));
}

