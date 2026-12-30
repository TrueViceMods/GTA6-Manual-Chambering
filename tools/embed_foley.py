"""Convert the four trimmed mono PCM16 WAV assets to C++ sample arrays."""
from pathlib import Path
import wave, struct
root = Path(__file__).resolve().parents[1]
with (root / "src/foley_samples.inc").open("w",encoding="utf-8") as out:
    out.write("// Original generated mechanical Foley, PCM16 mono 24000 Hz.\n")
    for name in ("light", "medium", "heavy", "long"):
        with wave.open(str(root/"assets"/(name+".wav")), "rb") as w:
            assert (w.getnchannels(),w.getsampwidth(),w.getframerate())==(1,2,24000)
            data=struct.unpack("<"+"h"*w.getnframes(),w.readframes(w.getnframes()))
        out.write("static constexpr int16_t "+("long_cue" if name=="long" else name)+"[] = {\n")
        for i in range(0,len(data),16): out.write("    "+",".join(map(str,data[i:i+16]))+",\n")
        out.write("};\n")
