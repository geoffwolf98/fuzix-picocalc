/* Runs lcdspi.c against a pretend ILI9488, and checks that the picture on it is
 * what the text says. See run.sh. */
#include SRC
spi_inst_t S1; spi_hw_t H; int dc,cs,irqoff;
extern int KEY; uint8_t i2c_kbd_shift,i2c_kbd_alt,i2c_kbd_ctrl; int read_i2c_kbd(void){int k=KEY;KEY=-1;return k;} int I2C_Send_RegData(int a,int b,char c){return 0;}
static uint8_t fb[480][320], cmd, arg[8]; static int na,x0,x1,y0,y1,x,y,nb; static uint32_t top; static uint8_t px;
void feed(const uint8_t*b,size_t n){ while(n--){uint8_t v=*b++;
 if(!dc){cmd=v;na=0;nb=0;x=x0;y=y0;continue;}
 if(cmd==0x2A||cmd==0x2B||cmd==0x37){ if(na<4)arg[na++]=v;
  if(cmd==0x37&&na==2)top=arg[0]<<8|arg[1];
  if(na==4){int a=arg[0]<<8|arg[1],c=arg[2]<<8|arg[3]; if(cmd==0x2A){x0=a;x1=c;}else if(cmd==0x2B){y0=a;y1=c;}}}
 else if(cmd==0x2C){ if(nb==1)px=v; if(++nb==3){nb=0; if(y<480&&x<320)fb[y][x]=px>0; if(++x>x1){x=x0;y++;}}}
}}

#include <stdlib.h>
int KEY=-1,AGAIN; void tty_picture(uint8_t d){AGAIN=d;} static void put(const char*s){for(;*s;s++){if(*s=='\n')lcd_putc(1,'\r');lcd_putc(1,*s);for(int n=rand()%9;n--;)lcd_getc(1);}if(scr->cursor_on&&scr==shown)cursor_draw(false);}
static int same(void){int bad=0;unsigned char b[64];for(int r=0;r<TERM_ROWS;r++)for(int c=0;c<TERM_COLS;c++)for(int y=0;y<CHAR_H;y++){term_pixels(b,term_line(r-scr->sb_view+SB_LINES)[c],y,GREEN,BLACK);
 for(int x=0;x<CHAR_W;x++)bad+=(b[x*3+1]>0)!=fb[(r*CHAR_H+y+top)%480][c*CHAR_W+x];}
 for(int y=TERM_ROWS*CHAR_H;y<320;y++)for(int x=0;x<320;x++)bad+=fb[(y+top)%480][x];return bad;}
static int fails; static void chk(const char*w,int ok){if(!ok){fails++;printf("FAIL %d cols: %s\n",TERM_COLS,w);}}
static int at(int r,int c,const char*t){return !memcmp(term_line(r)+c,t,strlen(t));}
static void key(int k){KEY=k;lcd_getc(1);}
static void shot(const char*f){FILE*h=fopen(f,"wb");fprintf(h,"P5 320 320 255\n");for(int y=0;y<320;y++)for(int x=0;x<320;x++)putc(fb[(y+top)%480][x]?255:0,h);fclose(h);}
int main(int argc,char**argv){lcd_init();memset(fb,0,sizeof fb);top=0;static const int m[]={40,32,53,64,80,64,40};char b[200];
 for(int k=0;k<7;k++){ for(int i=0;i<17+k;i++)put("junk\n"); chk("set",lcd_set_columns(1,m[k])==0&&TERM_COLS==m[k]&&(lcd_text_size(1)&255)==m[k]); chk("blank after change",!same()&&top==0);
  if(argc>1){for(int i=1;i<argc;i++){FILE*h=fopen(argv[i],"rb");int c;while((c=getc(h))!=EOF){if(c=='\n')lcd_putc(1,'\r');lcd_putc(1,c);}fclose(h);} if(scr->cursor_on&&scr==shown)cursor_draw(false);chk("file",!same());sprintf(b,"shot%d.pgm",m[k]);shot(b);continue;}
  int R=TERM_ROWS,C=TERM_COLS;
  for(int i=1;i<=700;i++){sprintf(b,"\nscroll %-4d ab~{}|gq",i);put(b);if(i%37==0)chk("scrolling",!same());} chk("last line",at(R-1,0,"scroll 700"));
#ifdef CONFIG_SCROLLBACK
  key(0xD6);chk("page up",scr->sb_view==R/2&&!same());for(int i=0;i<50;i++)key(0xD6);chk("oldest",scr->sb_view==SB_LINES-R&&!same());put("x");chk("back",scr->sb_view==0&&!same());
#else
  for(int i=0;i<50;i++)key(0xD6);for(int k=0;k<4;k++){static const int in[]={0xD6,0xD7,0xB5,0xB6};char g[9]="";int n=0,c;while(lcd_getc(1)>=0);i2c_kbd_shift=k>1;KEY=in[k];while(n<8&&(c=lcd_getc(1))>=0)g[n++]=c;g[n]=0;i2c_kbd_shift=0;chk("page keys",!strcmp(g,k&1?"\033[6~":"\033[5~"));}
  if(scr->cursor_on)cursor_draw(false);chk("no scroll back",scr->sb_view==0&&!same());put("x");chk("after page up",at(R-1,0,"scroll 700 ")&&!same());
#endif
  put("\r\033[K");for(int i=0;i<C+5;i++)b[i]='a'+i%26;b[C+5]=0;put(b);chk("wrap",at(R-2,0,"abc")&&scr->term_col==5&&!same());for(int i=0;i<10;i++)put("\b \b");put("Z");chk("rubout over wrap",term_line(R-2)[C-5]=='Z'&&term_line(R-2)[C-4]==' '&&!same());
  put("\033[H\033[J");chk("clear",at(0,0,"     ")&&!same());put("\033[5;10Hhere\033[1;1H\033[L\033[M\033H\033I");chk("insert",at(5,9,"here")&&!same());put("\033[999;999HQ");chk("corner",term_line(R-1)[C-1]=='Q'&&!same());
  int seen=0;put("\rA\b");for(int i=0;i<1000;i++){lcd_getc(1);seen+=scr->cursor_on;}chk("cursor",seen>450&&seen<550);
  for(long i=0;i<40000;i++){static const char q[]="\033\033\033[[;0123456789ABCDHIJKLMYefabc?h\b\n\r\t xyz";lcd_putc(1,rand()%9?q[rand()%(sizeof q-1)]:rand());if(rand()%50==0)lcd_getc(1);if(rand()%400==0){sb_scroll(rand()%60-30);sb_scroll(-200);}if(i%4000==0){if(scr->cursor_on&&scr==shown)cursor_draw(false);if(same()){chk("random",0);break;}}}
  put("\033x\033[0m\033[?25h");}

 /* two screens: random output to both, random switches and sizes */
 {static struct screen want; chk("other screen followed until used",screens[1].used==0&&screens[1].tf==screens[0].tf);
 for(long i=0;i<60000;i++){int d=1+(rand()&1);static const char q[]="\033\033\033[[;0123456789ABCDHIJKLMYefc?h\b\n\r\t xyzwv";
  struct screen*o=&screens[2-d]; want=*o; int os=lcd_shown();
  lcd_putc(d,rand()%9?q[rand()%(sizeof q-1)]:rand());
  if(memcmp(want.sb_text,o->sb_text,sizeof want.sb_text)||want.term_row!=o->term_row||want.term_col!=o->term_col||want.tf!=o->tf||os!=lcd_shown()){chk("screens kept apart",0);break;}
  if(rand()%40==0){lcd_getc(1);lcd_getc(2);}
  if(rand()%300==0){i2c_kbd_alt=1;KEY='1'+(rand()&1);int k=KEY-'0';int a=lcd_getc(1),b2=lcd_getc(2);i2c_kbd_alt=0;chk("switch",lcd_shown()==k&&a<0&&b2<0);}
  if(rand()%900==0){i2c_kbd_ctrl=1;KEY=0x81+(rand()&1);int k=KEY-0x80;lcd_getc(1);lcd_getc(2);i2c_kbd_ctrl=0;chk("ctrl switch",lcd_shown()==k);}
  if(rand()%1500==0){int c=m[rand()%5];lcd_set_columns(d,c);chk("own size",(lcd_text_size(d)&255)==c);}
  if(rand()%200==0){scr=shown;sb_scroll(rand()%50);if(rand()&1)sb_scroll(-200);}
  if(i%150==0){scr=shown;if(scr->cursor_on)cursor_draw(false);if(same()){chk("display matches the shown screen",0);break;}}}
 lcd_show(2);KEY='z';int a=lcd_getc(1);chk("hidden gets no keys",a==-1&&lcd_getc(2)=='z');lcd_show(1);lcd_show(9);chk("bad screen",lcd_shown()==1);
 scr=shown;put("\033x\033[H\033[J");lcd_set_columns(1,40);scr=shown;}
 /* a picture: only on its own screen, only the pixels asked for, and text ends it */
 {static uint8_t px8[100*120],px4[160*320],pal[768],want[320][320];static uint16_t span[640];struct lcd_picture p={30,40,100,100,120,8,0,px8,pal,span};
  for(int i=1;i<256;i++)pal[i*3+1]=255; put("some text\n"); int r=0;
  for(int round=0;round<60;round++){for(int i=0;i<sizeof px8;i++)px8[i]=rand()%2*(rand()%256);if(!round)memset(want,0,sizeof want);
   for(int y=0;y<100;y++){span[2*y]=rand()%130;span[2*y+1]=rand()%130;for(int x=span[2*y];x<span[2*y+1]&&x<100;x++)want[40+y][30+x]=px8[y*120+x]>0;}
   p.rows=span;if(round%7==6){p.rows=0;for(int y=0;y<100;y++)for(int x=0;x<100;x++)want[40+y][30+x]=px8[y*120+x]>0;}
   int q0=lcd_draw(1,&p);r|=q0!=(round?0:2);for(int i=0;i<300;i++)lcd_getc(1);KEY=0xD6;lcd_getc(1);
   if(memcmp(want,fb,sizeof want)){chk("picture",0);break;}} chk("picture on show",!r&&top==0);
  AGAIN=0;lcd_show(2);chk("text on the other screen",!same()&&!AGAIN);chk("not on show",lcd_draw(1,&p)==1&&!same());for(char*s="hello";*s;s++)lcd_putc(2,*s);
  lcd_show(1);int bad=0;for(int y=0;y<320;y++)for(int x=0;x<320;x++)bad+=fb[y][x];chk("back again",AGAIN==1&&!bad);
  {uint16_t none[200];memset(none,0,sizeof none);p.rows=none;chk("told that it is black",lcd_draw(1,&p)==2&&lcd_draw(1,&p)==0);}
  struct lcd_picture q={0,0,319,320,160,4,0,px4,pal,0};for(int i=0;i<sizeof px4;i++)px4[i]=rand();lcd_draw(1,&q);
  for(int y=0;y<320;y++)for(int x=0;x<320;x++)bad+=fb[y][x]!=(x<319&&(x&1?px4[y*160+x/2]&15:px4[y*160+x/2]>>4)!=0);chk("4 bits",!bad);
  put("more");chk("text ends it",at(scr->term_row,0,"more")&&!same()&&!scr->picture);lcd_draw(1,&q);chk("which one",lcd_draw(1,0)==0&&lcd_draw(2,0)==1);chk("ended",!scr->picture&&!same());
  lcd_show(2);lcd_draw(1,&q);lcd_putc(1,'x');scr=shown;chk("ended while hidden",!same());lcd_show(1);chk("and back",AGAIN==1&&!same());}
 chk("bad size refused",lcd_set_columns(1,41)==-1&&TERM_COLS==40); printf("%d failures\n",fails);return fails;}
