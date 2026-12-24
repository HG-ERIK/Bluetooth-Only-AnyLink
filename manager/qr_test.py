# Usage: python qr_test.py <qr_test.exe>. Needs opencv-python.
import subprocess, sys
import cv2, numpy as np

full = ("https://github.com/HG-ERIK/Bluetooth-Only-AnyLink/issues/new?title=Problem+report&body=" + "Ab0%0A" * 80)[:425]
for text in ("A", "https://example.com/?a=b+c%0Ad", full[:424], full):
    rows = subprocess.check_output([sys.argv[1], text], text=True).split()
    image = 255 - np.array([[int(c) for c in row] for row in rows], np.uint8) * 255
    image = cv2.copyMakeBorder(image, 4, 4, 4, 4, cv2.BORDER_CONSTANT, value=255)
    image = cv2.resize(image, None, fx=7, fy=7, interpolation=cv2.INTER_NEAREST)
    assert cv2.QRCodeDetector().detectAndDecode(image)[0] == text, len(text)
assert subprocess.call([sys.argv[1], full + "x"]) == 1
print("QR_OK")
