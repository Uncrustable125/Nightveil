"""Entry point for build_content.ps1: regenerates the parts named in NIGHTVEIL_PARTS."""
import os
import sys
import traceback
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

failed = []
for part in os.environ.get("NIGHTVEIL_PARTS", "assets,looks,props,animations,audio").split(","):
    try:
        __import__("make_" + part).main()
    except Exception:
        failed.append(part)
        unreal.log_error("NIGHTVEIL %s FAILED\n%s" % (part, traceback.format_exc()))
unreal.log("NIGHTVEIL content " + ("FAILED: " + ", ".join(failed) if failed else "OK"))
