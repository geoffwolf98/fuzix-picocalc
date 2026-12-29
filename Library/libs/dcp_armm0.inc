/*
 * The parts of dcp_instr.inc.S and dcp_canned.inc.S of the Raspberry Pi Pico SDK that
 * dcp_armm0.S needs, not changed.
 *
 * Copyright 2020 (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * Redistribution and use in source and binary forms, with or without modification, are permitted provided that the
 * following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following
 *    disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following
 *    disclaimer in the documentation and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
 * INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

.macro ADD0
 cdp p4,#0,c0,c0,c1,#0
.endm
.macro ADD1
 cdp p4,#1,c0,c0,c1,#0
.endm
.macro SUB1
 cdp p4,#1,c0,c0,c1,#1
.endm
.macro SQR0
 cdp p4,#2,c0,c0,c1,#0
.endm
.macro NRDD
 cdp p4,#8,c0,c0,c0,#1
.endm
.macro WXMD rl,rh
 mcrr p4,#0,\rl,\rh,c0
.endm
.macro WYMD rl,rh
 mcrr p4,#0,\rl,\rh,c1
.endm
.macro WEFD rl,rh
 mcrr p4,#0,\rl,\rh,c2
.endm
.macro WXUP rl,rh
 mcrr p4,#1,\rl,\rh,c0
.endm
.macro WYUP rl,rh
 mcrr p4,#1,\rl,\rh,c1
.endm
.macro WXMS rl,rh
 mcrr p4,#2,\rl,\rh,c0
.endm
.macro WXMO rl,rh
 mcrr p4,#3,\rl,\rh,c0
.endm
.macro WXDD rl,rh
 mcrr p4,#4,\rl,\rh,c0
.endm
.macro WXDQ rl,rh
 mcrr p4,#5,\rl,\rh,c0
.endm
.macro WXUC rl,rh
 mcrr p4,#6,\rl,\rh,c0
.endm
.macro WXIC rl,rh
 mcrr p4,#7,\rl,\rh,c0
.endm
.macro RCMP rt
 mrc p4,#0,\rt,c0,c0,#1
.endm
.macro REFD rl,rh
 mrrc p4,#0,\rl,\rh,c10
.endm
.macro RXMS rl,rh,s
 mrrc p4,#\s,\rl,\rh,c4
.endm
.macro RYMS rl,rh,s
 mrrc p4,#\s,\rl,\rh,c5
.endm
.macro RYMR rl,rh
 mrrc p4,#2,\rl,\rh,c1
.endm
.macro RXMQ rl,rh
 mrrc p4,#4,\rl,\rh,c1
.endm
.macro RDDA rl,rh
 mrrc p4,#1,\rl,\rh,c0
.endm
.macro RDDS rl,rh
 mrrc p4,#3,\rl,\rh,c0
.endm
.macro RDDM rl,rh
 mrrc p4,#5,\rl,\rh,c0
.endm
.macro RDDD rl,rh
 mrrc p4,#7,\rl,\rh,c0
.endm
.macro RDDQ rl,rh
 mrrc p4,#9,\rl,\rh,c0
.endm
.macro PCMP rt
 mrc2 p4,#0,\rt,c0,c0,#1
.endm
.macro PXMD rl,rh
 mrrc2 p4,#0,\rl,\rh,c8
.endm
.macro PYMD rl,rh
 mrrc2 p4,#0,\rl,\rh,c9
.endm

.macro dcp_dadd_m rzl,rzh,rxl,rxh,ryl,ryh
  WXUP \rxl,\rxh
  WYUP \ryl,\ryh
  ADD0
  ADD1
  NRDD
  RDDA \rzl,\rzh
.endm

.macro dcp_dsub_m rzl,rzh,rxl,rxh,ryl,ryh
  WXUP \rxl,\rxh
  WYUP \ryl,\ryh
  ADD0
  SUB1
  NRDD
  RDDS \rzl,\rzh
.endm

.macro dcp_dmul_m rzl,rzh,rxl,rxh,ryl,ryh,ra,rb,rc,rd,re,rf,rg
  WXUP \rxl,\rxh
  WYUP \ryl,\ryh
  RXMS \ra,\rb,0
  RYMS \rc,\rd,0
  umull \re,\rf,\ra,\rc
  movs \rg,#0
  umlal \rf,\rg,\ra,\rd
  umlal \rf,\rg,\rb,\rc
  WXMS \re,\rf
  movs \re,#0
  umlal \rg,\re,\rb,\rd
  WXMO \rg,\re
  NRDD
  RDDM \rzl,\rzh
.endm

.macro dcp_ddiv_m rzl,rzh,rxl,rxh,ryl,ryh,ra,rb,rc,rd,re
  WXUP \rxl,\rxh
  WYUP \ryl,\ryh
  RYMR \ra,\rb
  umull \rb,\rc,\ra,\rb
  mvn \rc,\rc,lsl #2
  smmlar \ra,\rc,\ra,\ra
  smmulr \rc,\rc,\rc
  smmlar \ra,\rc,\ra,\ra
  sub \re,\ra,\ra,lsr #31
  RXMS \rc,\rd,0
  smmulr \rb,\re,\rd
  RYMS \rc,\rd,1
  umull \rc,\ra,\rb,\rc
  mla \ra,\rb,\rd,\ra
  RXMS \rc,\rd,4
  sub \ra,\rc,\ra
  smmulr \rc,\ra,\re
  mov \rd,\rb,lsr #4
  adds \ra,\rc,\rb,lsl #28
  adc \rb,\rd,\rc,asr #31
  orr \ra,\ra,\rb,lsr #21
  bic \ra,\ra,\rb,lsr #22
  bic \ra,\ra,#7
  RYMS \rc,\rd,7
  umull \rd,\re,\ra,\rc
  RYMS \rc,\rd,7
  mla \re,\ra,\rd,\re
  mla \re,\rb,\rc,\re
  RXMS \rc,\rd,0
  sub \re,\re,\rc,lsl #18
  orr \ra,\ra,\re,lsr #29
  sub \ra,\ra,#1
  WXDD \ra,\rb
  NRDD
  RDDD \rzl,\rzh
.endm

.macro dcp_dsqrt_m rzl,rzh,rxl,rxh,ra,rb,rc,rd,re
  WXUP \rxl,\rxh
  SQR0
  RXMQ \rc,\rd
  umull \ra,\rb,\rc,\rc
  umull \ra,\rb,\rb,\rd
  mov \rb,\rb,lsl #3
  sub \rb,\rb,#2147483648
  smmlsr \rc,\rc,\rb,\rc
  umull \ra,\rb,\rc,\rc
  umull \ra,\rb,\rb,\rd
  movs \ra,\ra,lsr #28
  adc \rb,\ra,\rb,lsl #4
  smmulr \ra,\rb,\rc
  sub \rc,\rc,\ra,asr #1
  umull \ra,\rb,\rc,\rd
  mov \rb,\rb,lsr #1
  umull \rd,\ra,\rb,\rb
  RXMS \ra,\re,6
  sub \rd,\ra,\rd
  smmulr \rd,\rd,\rc
  add \rb,\rb,\rd,asr #28
  mov \rd,\rd,lsl #4
  bic \rd,\rd,#255
  orr \rd,\rd,#128
  umull \re,\rc,\rd,\rd
  mul \re,\rb,\rb
  umlal \rc,\re,\rb,\rd
  umlal \rc,\re,\rb,\rd
  sub \re,\re,\ra
  orr \rd,\rd,\re,lsr #24
  sub \rd,\rd,#11
  WXDQ \rd,\rb
  NRDD
  RDDQ \rzl,\rzh
.endm

.macro dcp_dcmp_m rz,rxl,rxh,ryl,ryh
  WXUP \rxl,\rxh
  WYUP \ryl,\ryh
  ADD0
  RCMP \rz
.endm

.macro dcp_int2double_m rzl,rzh,rx
  WXIC \rx,\rx
  ADD0
  SUB1
  NRDD
  RDDS \rzl,\rzh
.endm

.macro dcp_uint2double_m rzl,rzh,rx
  WXUC \rx,\rx
  ADD0
  SUB1
  NRDD
  RDDS \rzl,\rzh
.endm
