#!/usr/bin/env python3
"""NP37: writes src/np_tile_asm.c: the 8x8 tile loops of the whole-picture renderer.
void np_tXYZ(unsigned short *d, const unsigned short *src, int rows, const unsigned *tab, int srcStep, int pitch)  (steps in bytes)
X: O every pixel is written (index 0 = background colour, in the table), T index 0 is transparent
Y: N normal, F flipped left-right      Z: A d is word aligned, U it is not"""
import os
o=[]
def L(s): o.append('    '+s)
def lab(s): o.append(s+':')
def loads(F):
    sh=[('0xf000','lsr #10'),('0x0f00','lsr #6'),('0x00f0','lsr #2'),('0x000f','lsl #2')]
    if F: sh=sh[::-1]
    R=['r5','r6','r7','r8']
    L('and r5, r9, #%s'%sh[0][0]); L('and r6, r9, #%s'%sh[1][0]); L('ldr r5, [r3, r5, %s]'%sh[0][1])
    L('and r7, r9, #%s'%sh[2][0]); L('ldr r6, [r3, r6, %s]'%sh[1][1])
    L('and r8, r9, #%s'%sh[3][0]); L('ldr r7, [r3, r7, %s]'%sh[2][1]); L('ldr r8, [r3, r8, %s]'%sh[3][1])
def store(U):
    if not U: L('stmia r0, {r5-r8}'); return
    L('strh r5, [r0]'); L('mov r5, r5, lsr #16'); L('orr r5, r5, r6, lsl #16'); L('mov r6, r6, lsr #16'); L('orr r6, r6, r7, lsl #16')
    L('mov r7, r7, lsr #16'); L('orr r7, r7, r8, lsl #16'); L('mov r8, r8, lsr #16'); L('add r10, r0, #2'); L('stmia r10, {r5-r7}'); L('strh r8, [r0, #14]')
for X in 'OT':
  for F in 'NF':
    for Z in 'AU':
      n='np_t'+X+F+Z; f=F=='F'
      o.append('    .global '+n); lab(n)
      L('stmfd sp!, {r4-r11}'); L('ldr r4, [sp, #32]'); L('ldr r12, [sp, #36]')
      if X=='O':
          lab(n+'_1'); L('ldrh r9, [r1], r4'); L('subs r2, r2, #1'); loads(f); store(Z=='U'); L('add r0, r0, r12'); L('bne '+n+'_1')
      else:
          L('mov r11, #0x5500'); L('orr r11, r11, #0x55')
          lab(n+'_1'); L('ldrh r9, [r1], r4'); L('cmp r9, #0'); L('beq '+n+'_3'); L('orr r10, r9, r9, lsr #1'); L('and r10, r10, r11'); L('cmp r10, r11'); L('beq '+n+'_2')
          sh=[(0xf000,'lsr #10',0xc000,0x3000),(0x0f00,'lsr #6',0x0c00,0x0300),(0x00f0,'lsr #2',0xc0,0x30),(0x000f,'lsl #2',0xc,3)]
          if f: sh=[(a,b,d,c) for a,b,c,d in sh[::-1]]
          for k,(m,s,hi,lo) in enumerate(sh):
              e=n+'_n%d'%k
              L('ands r10, r9, #0x%x'%m); L('beq '+e); L('ldr r5, [r3, r10, %s]'%s); L('tst r10, #0x%x'%hi); L('strneh r5, [r0, #%d]'%(4*k))
              L('tst r10, #0x%x'%lo); L('movne r5, r5, lsr #16'); L('strneh r5, [r0, #%d]'%(4*k+2)); lab(e)
          lab(n+'_3'); L('subs r2, r2, #1'); L('add r0, r0, r12'); L('bne '+n+'_1'); L('ldmfd sp!, {r4-r11}'); L('bx lr')
          lab(n+'_2'); loads(f); store(Z=='U'); L('subs r2, r2, #1'); L('add r0, r0, r12'); L('bne '+n+'_1')
      L('ldmfd sp!, {r4-r11}'); L('bx lr')
h='''/* NP37: the 8x8 tile loops of the whole-picture renderer (graphics.c), written by tools/mktile.py.
 * np_tO..: every pixel (index 0 = the background colour, already in the table);
 * np_tT..: index 0 is transparent. N normal, F flipped; A destination word aligned, U not. */
#ifdef __arm__
__asm__(
".text\\n"
".align 2\\n"
".code 32\\n"
'''
p=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','src','np_tile_asm.c')
open(p,'w').write(h+''.join('"%s\\n"\n'%x for x in o)+');\n#endif\n'); print(len(o),'lineas')
