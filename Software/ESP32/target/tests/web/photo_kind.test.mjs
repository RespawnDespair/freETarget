import test from 'node:test';
import assert from 'node:assert/strict';
import { kindOf } from '../../web/photo_kind.js';

const of = (text) => Uint8Array.from(text, (c) => c.charCodeAt(0));
test('what a file really is', () => {
  for (const [text, kind] of [['\xff\xd8\xff\xe0..JFIF', 'jpeg'], ['\x89PNG\r\n', 'png'], ['GIF89a', 'gif'], ['RIFF1234WEBPVP8', 'webp'], ['\0\0\0\x24ftypheic', 'heic'], ['\0\0\0\x24ftypmif1', 'heic'], ['\0\0\0\x1cftypavif', 'avif'], ['', 'empty'], ['<html>', 'other']]) assert.equal(kindOf(of(text)), kind, text);
});
