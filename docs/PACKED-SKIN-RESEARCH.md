# Opt-in exact model storage (not a released feature)
The canonical MediaPipe model remains the same file and SHA. A generated,
optional Gradle transform uses independent raw-DEFLATE blocks with a
reversible four-byte lane shuffle if it reduces size. A bounded InputStream
restores at most a 262,144-byte block; the existing store writes a private
temporary file, verifies original SHA-256 and size, then atomically publishes.
No network, new model, dependency, lossy storage or source model deletion.
The stream checks per-block length/mode, compressed bound, exact inflater
termination, no extra output, no extra compressed/tail bytes, original
pin and original integrity at publication. Early cancellation still comes
through the existing store.

Research only: `-Pspk.packSkin=true`. Default false. Normal APKs still
contain the original TFLite; the packed candidate avoids packaging both copies.
The direct-asset backend diagnostic only targets ordinary unpacked APKs.
Before promotion, test a real first skin mask after a clean install, warm
reuse, low memory, broken/truncated asset, cancel/retry, and existing recipe
compatibility on Snapdragon and Dimensity; no normal startup penalty is
expected because this is lazy but that needs real-device confirmation.

Actual isolated Linux JDK21/ECJ Java decoder of the exact Python package:
three JUnit tests (normal+odd tails; truncations, malicious bounds/tail,
digest) passed. 21 interleaved raw and packed read+SHA (42 original hashes
verified, no disk writes): p50 15.71 ms raw versus 48.48 ms restored (+32.76
ms). The Python-generated packed model is 13,923,412 B vs 16,371,837 B
(2,448,425 B reduction in local asset; actual APK compression overhead
requires real build). Do not confuse these with phone wall time,
full inference setup, energy, or total install-space saving. Warm use
loads the same verified original file.
