//Keyboard layouts: TempleOS itself takes every keyboard for a US one.  Type
//  Kbd("IT");
//and the keys type what is printed on an Italian keyboard, "DE" for a German
//one, "US" to go back.  Kbd; says which one is on.
//mkusb.py puts this file in the image as /Adam/Kbd.HC.Z, loaded at boot.
//
//The next boot uses the same layout: Kbd() puts it in ~/Registry.HC, whose
//"Adam" part TempleOS runs at every boot.  On the USB stick that file is in RAM
//and gone at power-off, but HDInstall copies it to the hard disk with the rest.
//
//The kernel has three tables of what keys type: alone, with Shift and with
//Ctrl.  Kbd() writes the layout into them.  They end before the key left of Z,
//which US keyboards don't have, and there is none for AltGr, which the kernel
//takes for Alt.  So Kbd() also turns the kernel's KbdMsgsQue(), which hands the
//keys to the window in front, into a jump to KbdMsgs(), which knows both.
//
//For another layout, add it to kbd_layouts.  This file is UTF-8; mkusb.py turns
//it into TempleOS's characters, those of the first PCs (code page 437).

#ifndef KBD_KEYS //Load it once.  A copy loaded again from a window would go when
//that window is closed, and the kernel would still jump to it.

#define KBD_ALTGR	0xB8	//Scan code of AltGr, the Alt key on the right.
#define KBD_102		0x56	//And of the key left of Z.
#define KBD_KEYS	48
#define KBD_LAYOUTS	3

U8 kbd_keys[KBD_KEYS]={ //Scan codes of the keys, row by row as they lie on a European keyboard.
  0x29,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,
  0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,
  0x1E,0x1F,0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x2B,
  KBD_102,0x2C,0x2D,0x2E,0x2F,0x30,0x31,0x32,0x33,0x34,0x35
};

class CKbdLayout
{
  U8 *name,
	*plain,*shift,*altgr; //What each of kbd_keys types: alone, with Shift, with AltGr.
};

//A space is a key that types nothing, because TempleOS has no character for what
//is printed there: the section sign and the acute accent.  With AltGr (the euro)
//such a key types what it does without.
//~ and ` are on no Italian key, but HolyC needs them.  They are where Linux has
//them: AltGr with the two keys left of BACKSPACE.
CKbdLayout kbd_layouts[KBD_LAYOUTS]={
  {"US",
	"`1234567890-="   "qwertyuiop[]" "asdfghjkl;'\\" " zxcvbnm,./",
	"~!@#$$%^&*()_+"  "QWERTYUIOP{}" "ASDFGHJKL:\"|" " ZXCVBNM<>?",
	""},
  {"DE",
	"^1234567890ß "   "qwertzuiopü+" "asdfghjklöä#"  "<yxcvbnm,.-",
	"°!\" $$%&/()=?`" "QWERTZUIOPÜ*" "ASDFGHJKLÖÄ'"  ">YXCVBNM;:_",
	"  ²    {[]}\\ "  "@          ~" "            "  "|      µ   "},
  {"IT",
	"\\1234567890'ì"  "qwertyuiopè+" "asdfghjklòàù"  "<zxcvbnm,.-",
	"|!\"£$$%&/()=?^" "QWERTYUIOPé*" "ASDFGHJKLç° "  ">ZXCVBNM;:_",
	"           `~"   "          []" "         @# "  "           "}
};

extern U8 scan_code_map[0x100],num_lock_map[0x100]; //The kernel's: which keys it takes for which others,
_extern NORMAL_KEY_SCAN_DECODE_TABLE U8 kbd_plain[0x50]; //and what they type.
_extern SHIFT_KEY_SCAN_DECODE_TABLE U8 kbd_shift[0x50];
_extern CTRL_KEY_SCAN_DECODE_TABLE U8 kbd_ctrl[0x50];

U8 *kbd_layout="US",
   kbd_102[2],		//What the key left of Z types, alone and with Shift,
   kbd_altgr[0x100];	//and what every key types with AltGr, by scan code.
Bool kbd_altgr_down=FALSE;

I64 KbdMsgs()
{//The kernel's KbdMsgsQue(), knowing AltGr and the key left of Z.
  I64 ch,sc,res=MSG_NULL;
  CTask *task=sys_focus_task;
  if (task) {
    while (FifoI64Rem(kbd.scan_code_fifo,&sc)) {
      if (sc.u8[0]==KBD_ALTGR) //Several keys can be waiting here, so what counts is whether it was down by then, not now.
	kbd_altgr_down=!(sc&SCF_KEY_UP);
      else {
	ch=ScanCode2Char(sc);
	if (sc.u8[0]==KBD_102)
	  ch=kbd_102[Bt(&sc,SCf_SHIFT)^Bt(&sc,SCf_CAPS)];
	if (kbd_altgr_down && kbd_altgr[sc.u8[0]]) {
	  ch=kbd_altgr[sc.u8[0]];
	  if (sc&SCF_SHIFT && (ch=='[' || ch==']'))
	    ch+='{'-'['; //Italian keyboards have { and } there.
	}
	if (sc.u8[4]==0xB5) //The number pad's /, which the kernel takes for the key that has / on US keyboards.
	  ch='/';
	if (sc&SCF_KEY_UP)
	  res=MSG_KEY_UP;
	else
	  res=MSG_KEY_DOWN;
	TaskMsg(task,0,res,ch,sc,0);
      }
    }
    kbd_altgr_down=Bt(kbd.down_bitmap,KBD_ALTGR); //No key is waiting any more.  Some may have been thrown away unseen.
  }
  return res;
}

U8 KbdCh(U8 *st,I64 i)
{//Character i of one of a layout's strings, 0 if there is none.
  if (i>=StrLen(st) || st[i]==' ')
    return 0;
  return st[i];
}

#help_index "Keyboard Devices;Cmd Line (Typically)"
public U0 Kbd(U8 *layout=NULL,Bool save=TRUE)
{//Set keyboard layout: "US", "DE" or "IT". Kbd; tells which it is.
  I64 i,j,sc,ch;
  CKbdLayout *l;
  U8 *old=&KbdMsgsQue;
  for (i=0;i<KBD_LAYOUTS;i++) {
    l=&kbd_layouts[i];
    if (layout && !StrICmp(layout,l->name)) {
      for (j=0;j<KBD_KEYS;j++) {
	sc=kbd_keys[j];
	ch=KbdCh(l->plain,j);
	kbd_altgr[sc]=KbdCh(l->altgr,j);
	if (sc==KBD_102) {
	  kbd_102[0]=ch;
	  kbd_102[1]=KbdCh(l->shift,j);
	} else {
	  kbd_plain[sc]=ch;
	  kbd_shift[sc]=KbdCh(l->shift,j);
	  if ('a'<=ch<='z')
	    ch+=CH_CTRLA-'a';
	  kbd_ctrl[sc]=ch;
	}
      }
      sc=SC_ALT; //On a US keyboard the right Alt key is an Alt key,
      if (*l->altgr)
	sc=0; //elsewhere it is not taken for another key.
      scan_code_map[KBD_ALTGR]=num_lock_map[KBD_ALTGR]=sc;
      *old=0xE9; //Make the kernel's KbdMsgsQue() a JMP to KbdMsgs().
      *(old+1)(I32 *)=&KbdMsgs-old-5;
      kbd_layout=l->name;
      if (save)
	RegWrite("Adam/Kbd","Kbd(\"%s\",FALSE);\n",l->name);
      "Keyboard: %s\n",l->name;
      return;
    }
  }
  if (layout)
    "There is no layout \"%s\".\n",layout;
  "Keyboard: %s.  To change it:\n",kbd_layout;
  for (i=0;i<KBD_LAYOUTS;i++)
    " Kbd(\"%s\");",kbd_layouts[i].name;
  '\n';
}
#help_index ""

#endif
