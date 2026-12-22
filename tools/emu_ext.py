"""phys_emu.py に無い命令を足し、call [esp+n] の誤りを直す。phys_emu.py は書き換えず、trans() のソースに分岐を差し込んで差し替える。
使い方: import emu_ext as E   (中身は phys_emu そのもの)"""
import inspect, sys
import phys_emu as E
ADD = '''        elif m == "movsd" and i.bytes[0] == 0xa5: e("S4(r[7], L4(r[6])); r[6] += 4; r[7] += 4")
        elif m == "stosd": e("S4(r[7], r[0]); r[7] += 4")
        elif m == "fptan": e("st[-1] = math.tan(st[-1]); st.append(1.0)")
        elif m == "fprem": e("st[-1] = math.fmod(st[-1], st[-2]); SW[0] = 0")
'''
_s = inspect.getsource(E.trans); _k = "        else: e(f\"raise Exception('unimpl"
assert _s.count(_k) == 1
# phys_emu.py の call は esp を減らした後に行き先を読むので、call [esp+n] の行き先がずれる。先に読むよう直す
_c = 'e("r[4] -= 4"); e(f"t = {g(0)}"); e(f"S4(r[4], {a})")'; assert _s.count(_c) == 1
_s = _s.replace(_c, 'e(f"t = {g(0)}"); e("r[4] -= 4"); e(f"S4(r[4], {a})")')
exec(compile(_s.replace(_k, ADD + _k), "emu_ext", "exec"), E.__dict__)
sys.modules[__name__] = E
