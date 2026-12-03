# Lists top-level-ish X windows on $DISPLAY: id, x, y, w, h, name (mapped ones).
import ctypes, ctypes.util, sys
x = ctypes.cdll.LoadLibrary(ctypes.util.find_library("X11"))
x.XOpenDisplay.restype = ctypes.c_void_p
d = x.XOpenDisplay(None)
x.XDefaultRootWindow.restype = ctypes.c_ulong
x.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
root = x.XDefaultRootWindow(d)
class XWA(ctypes.Structure):
    _fields_ = [("x",ctypes.c_int),("y",ctypes.c_int),("width",ctypes.c_int),("height",ctypes.c_int),("bw",ctypes.c_int),("depth",ctypes.c_int),("visual",ctypes.c_void_p),("root",ctypes.c_ulong),("cls",ctypes.c_int),("bit_gravity",ctypes.c_int),("win_gravity",ctypes.c_int),("backing_store",ctypes.c_int),("backing_planes",ctypes.c_ulong),("backing_pixel",ctypes.c_ulong),("save_under",ctypes.c_int),("colormap",ctypes.c_ulong),("map_installed",ctypes.c_int),("map_state",ctypes.c_int),("all_event_masks",ctypes.c_long),("your_event_mask",ctypes.c_long),("do_not_propagate_mask",ctypes.c_long),("override_redirect",ctypes.c_int),("screen",ctypes.c_void_p)]
def walk(w, depth):
    r = ctypes.c_ulong(); p = ctypes.c_ulong(); ch = ctypes.POINTER(ctypes.c_ulong)(); n = ctypes.c_uint()
    x.XQueryTree.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)), ctypes.POINTER(ctypes.c_uint)]
    if not x.XQueryTree(d, w, ctypes.byref(r), ctypes.byref(p), ctypes.byref(ch), ctypes.byref(n)): return
    for i in range(n.value):
        c = ch[i]
        name = ctypes.c_char_p()
        x.XFetchName.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_char_p)]
        x.XFetchName(d, c, ctypes.byref(name))
        a = XWA(); x.XGetWindowAttributes.argtypes=[ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(XWA)]; x.XGetWindowAttributes(d, c, ctypes.byref(a))
        tx = ctypes.c_int(); ty = ctypes.c_int(); cc = ctypes.c_ulong()
        x.XTranslateCoordinates.argtypes=[ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong, ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_ulong)]
        x.XTranslateCoordinates(d, c, root, 0, 0, ctypes.byref(tx), ctypes.byref(ty), ctypes.byref(cc))
        if a.map_state == 2 and (name.value or "-all" in sys.argv):
            print(hex(c), tx.value, ty.value, a.width, a.height, (name.value or b"?").decode(errors="replace"))
        if depth < 2: walk(c, depth + 1)
walk(root, 0)
