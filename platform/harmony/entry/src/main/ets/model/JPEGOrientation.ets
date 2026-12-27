// JPEG EXIF orientation: flip in source coordinates, then clockwise rotation.
// Huawei image.PropertyKey.ORIENTATION may return the EXIF number or English
// TIFF name. Unavailable/unknown metadata leaves the decoded pixels alone.
export interface JPEGOrientation {
  horizontal: boolean;
  vertical: boolean;
  clockwise: number;
}
export function jpegOrientation(value: string): JPEGOrientation {
  const key = value.trim().toLowerCase();
  if (key === '2' || key === 'top-right') {
    return { horizontal: true, vertical: false, clockwise: 0 };
  }
  if (key === '3' || key === 'bottom-right') {
    return { horizontal: false, vertical: false, clockwise: 180 };
  }
  if (key === '4' || key === 'bottom-left') {
    return { horizontal: false, vertical: true, clockwise: 0 };
  }
  if (key === '5' || key === 'left-top') {
    return { horizontal: true, vertical: false, clockwise: 270 };
  }
  if (key === '6' || key === 'right-top') {
    return { horizontal: false, vertical: false, clockwise: 90 };
  }
  if (key === '7' || key === 'right-bottom') {
    return { horizontal: true, vertical: false, clockwise: 90 };
  }
  if (key === '8' || key === 'left-bottom') {
    return { horizontal: false, vertical: false, clockwise: 270 };
  }
  return { horizontal: false, vertical: false, clockwise: 0 };
}
