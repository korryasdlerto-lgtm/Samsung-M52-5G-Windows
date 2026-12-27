# Case-insensitive view of the WDK/SDK include folders for clang on Linux (the Microsoft headers mix upper and lower case).
import json, os, sys
out, dirs = sys.argv[1], sys.argv[2:]
def node(path, name):
    if os.path.isdir(path):
        return {"type": "directory", "name": name, "contents": [node(os.path.join(path, e), e) for e in sorted(os.listdir(path))]}
    return {"type": "file", "name": name, "external-contents": path}
json.dump({"version": 0, "case-sensitive": "false", "roots": [node(os.path.abspath(d), os.path.abspath(d)) for d in dirs]}, open(out, "w"))
