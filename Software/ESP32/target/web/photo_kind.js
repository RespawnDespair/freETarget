// What a file really is, from its first bytes: the name does not say it. Returns 'jpeg', 'png', 'webp', 'gif', 'heic', 'avif', 'empty' or 'other'.
export function kindOf(bytes) {
  const text = (from, to) => String.fromCharCode(...bytes.slice(from, to));
  if (!bytes.length) return 'empty';
  if (bytes[0] === 0xff && bytes[1] === 0xd8) return 'jpeg';
  if (text(1, 4) === 'PNG') return 'png';
  if (text(0, 3) === 'GIF') return 'gif';
  if (text(0, 4) === 'RIFF' && text(8, 12) === 'WEBP') return 'webp';
  if (text(4, 8) === 'ftyp') return text(8, 12).startsWith('avi') ? 'avif' : 'heic';
  return 'other';
}
