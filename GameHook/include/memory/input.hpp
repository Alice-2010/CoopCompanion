#pragma once

#define OFFSET_CKINPUT 0x18
#define OFFSET_CKKEYBOARD 0xC
#define OFFSET_INPUT_DEVICE_IN_EDIT_COMBINED 0x14
#define OFFSET_INPUT_DEVICE_P1 0x1C
#define OFFSET_INPUT_DEVICE_P2 0x20

// Values used by field at CKInput[0x14]
#define INPUT_DEVICE_EDIT_UNASSIGNED 4
#define INPUT_DEVICE_EDIT_P1_KBM 5
#define INPUT_DEVICE_EDIT_P1_PAD1 6
#define INPUT_DEVICE_EDIT_P1_PAD2 7
#define INPUT_DEVICE_EDIT_P1_KBM_P2_PAD1 8
#define INPUT_DEVICE_EDIT_P1_KBM_P2_PAD2 9
#define INPUT_DEVICE_EDIT_P1_PAD1_P2_KBM 10
#define INPUT_DEVICE_EDIT_P1_PAD2_P2_KBM 11
#define INPUT_DEVICE_EDIT_P1_PAD1_P2_PAD2 12
#define INPUT_DEVICE_EDIT_P1_PAD2_P2_PAD1 13

// Values used by fields at CKInput[0x1C] and CKInput[0x20]
// Value 0 is only used by CKInput[0x20]
// Value 4 is only used by CKInput[0x1C]
#define INPUT_DEVICE_UNASSIGNED 0
#define INPUT_DEVICE_KBM 1
#define INPUT_DEVICE_PAD1 2
#define INPUT_DEVICE_PAD2 3
#define INPUT_DEVICE_EDITING 4

typedef struct WIN32_CKKeyboard
{
    char m_padding1[0x5];
    char m_esc;
    char m_1;
    char m_2;
    char m_3;
    char m_4;
    char m_5;
    char m_6;
    char m_7;
    char m_8;
    char m_9;
    char m_0;
    char m_hyphen;
    char m_padding2;
    char m_backspace;
    char m_tab;
    char m_q;
    char m_w;
    char m_e;
    char m_r;
    char m_t;
    char m_y;
    char m_u;
    char m_i;
    char m_o;
    char m_p;
    char m_equals;
    char m_enter;
    char m_lCtrl;
    char m_a;
    char m_s;
    char m_d;
    char m_f;
    char m_g;
    char m_h;
    char m_j;
    char m_k;
    char m_l;
    char m_semicolon;
    char m_hashtag;
    char m_padding3[0xF];
    char m_rShift;
    char m_padding4[0x2];
    char m_space;
    char m_padding5[0x3F];
    char m_upArrow;
    char m_padding6;
    char m_leftArrow;
    char m_downArrow;
    char m_padding7;
    char m_rightArrow;
} WIN32_CKKeyboard;

int GetInputDevicesInEdit();
void SetInputDevicesInEdit(int);
int GetInputDeviceP1();
int GetInputDeviceP2();
WIN32_CKKeyboard GetKeyboardState();
