// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include "demo.h"
float since(int voice, float t);                    // seconds since that voice last played
float hit(int voice, float t, float fall);          // 1 when it plays, then it falls to 0
int   last_note(int voice);
bool  box_init(void);   void box_draw(uint16_t* p, float t, float bar, frame_t* f);         // box.c: the music box's cylinder
bool  dream_init(void); void fall_draw(uint16_t* p, float t, float bar, frame_t* f);        // dream.c: down the tunnel of quilts
void  sheep_draw(uint16_t* p, float t, float bar, frame_t* f);                              // dream.c: sheep over a fence
