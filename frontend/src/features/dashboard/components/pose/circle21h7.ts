/*
 * Circle21h7 data from AprilTag's tagCircle21h7.c.
 * Copyright (C) 2013-2016, The Regents of The University of Michigan.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 * The views and conclusions contained in the software and documentation are
 * those of the authors and should not be interpreted as representing official
 * policies, either expressed or implied, of the Regents of The University of
 * Michigan.
 */

const codes = [
    0x157863, 0x047e28, 0x1383ed, 0x00953c, 0x0da68b, 0x1cac50,
    0x0bb215, 0x16ceee, 0x05d4b3, 0x1ff751, 0x0efd16, 0x072b3e,
    0x163103, 0x106e56, 0x1996b9, 0x0c0234, 0x0624d2, 0x1fa985,
    0x0344a5, 0x0762fb, 0x19e92b, 0x043755, 0x01a4f4, 0x10fad8,
    0x001b52, 0x17e59f, 0x0e6f70, 0x0ed47a, 0x0c9931, 0x014df2,
    0x0a06f1, 0x0e5041, 0x12ec03, 0x16724e, 0x0af1a5, 0x08a8ac,
    0x015b39, 0x1ec1e3,
];

const bits = [
    [1, -2], [2, -2], [3, -2], [1, 1], [2, 1],
    [6, 1], [6, 2], [6, 3], [3, 1], [3, 2],
    [3, 6], [2, 6], [1, 6], [3, 3], [2, 3],
    [-2, 3], [-2, 2], [-2, 1], [1, 3], [1, 2], [2, 2],
];

export const CIRCLE21H7_COUNT = codes.length;
export const CIRCLE21H7_IMAGE_PIXELS = 9;
export const CIRCLE21H7_MARGIN_PIXELS = 2;
export const CIRCLE21H7_PIXELS = CIRCLE21H7_IMAGE_PIXELS + 2 * CIRCLE21H7_MARGIN_PIXELS;
export const CIRCLE21H7_BORDER = 5;

export function makeCircle21h7Atlas(): HTMLCanvasElement {
    const canvas = document.createElement("canvas");
    canvas.width = CIRCLE21H7_PIXELS * codes.length;
    canvas.height = CIRCLE21H7_PIXELS;
    const context = canvas.getContext("2d");
    if (!context) throw new Error("Cannot create the AprilTag atlas");
    context.fillStyle = "#fff";
    context.fillRect(0, 0, canvas.width, canvas.height);
    codes.forEach((code, id) => {
        const x = id * CIRCLE21H7_PIXELS + CIRCLE21H7_MARGIN_PIXELS;
        const y = CIRCLE21H7_MARGIN_PIXELS;
        context.fillStyle = "#000";
        context.fillRect(x + 1, y + 1, 7, 7);
        context.fillStyle = "#fff";
        context.fillRect(x + 2, y + 2, 5, 5);
        bits.forEach(([bitX, bitY], index) => {
            context.fillStyle = code & (1 << (20 - index)) ? "#fff" : "#000";
            context.fillRect(x + bitX + 2, y + bitY + 2, 1, 1);
        });
    });
    return canvas;
}
