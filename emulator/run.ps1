# run.ps1 -Seconds 15 -Shots 3 -Image path -Tag name : runs Flycast in emulator\work_<name>, saves shots + serial text there, closes only the instance it started
param([double]$Seconds = 15, [int]$Shots = 3, [string]$Image = "G:\Crazy Taxi 3\build\disc\gdi\ct3dc.gdi", [string]$Tag = "run")
$root = "G:\Crazy Taxi 3\emulator"
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Text; using System.Drawing; using System.Runtime.InteropServices;
public class Cap {
 delegate bool EP(IntPtr h, IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(EP f, IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
 [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
 [DllImport("kernel32.dll")] static extern bool FreeConsole(); [DllImport("kernel32.dll")] static extern bool AttachConsole(uint p);
 [DllImport("kernel32.dll", CharSet=CharSet.Unicode)] static extern IntPtr CreateFile(string n, uint a, uint s, IntPtr z, uint c, uint f, IntPtr t);
 [DllImport("kernel32.dll", CharSet=CharSet.Unicode)] static extern bool ReadConsoleOutputCharacter(IntPtr h, StringBuilder b, uint n, uint xy, out uint r);
 [DllImport("kernel32.dll")] static extern bool GetConsoleScreenBufferInfo(IntPtr h, out INFO i);
 [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
 struct RECT { public int l, t, r, b; } struct INFO { public short w, h, cx, cy; public ushort a; public short l, t, r, b, mw, mh; }
 public static string Shot(uint pid, string f) { string res = "no window";
  EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p != pid || !IsWindowVisible(h)) return true; var s = new StringBuilder(200); GetWindowText(h, s, 200); if (s.ToString().Contains("Serial") || s.Length == 0) return true;
   RECT r; GetClientRect(h, out r); if (r.r < 1) return true;
   using (var b = new Bitmap(r.r, r.b)) { using (var g = Graphics.FromImage(b)) { var d = g.GetHdc(); PrintWindow(h, d, 3); g.ReleaseHdc(d); } b.Save(f); } res = s + " " + r.r + "x" + r.b; return false; }, IntPtr.Zero); return res; }
 public static string Con(uint pid) { FreeConsole(); if (!AttachConsole(pid)) return "(no serial console)"; var h = CreateFile("CONOUT$", 0xC0000000, 3, IntPtr.Zero, 3, 0, IntPtr.Zero); INFO i; var o = new StringBuilder();
  if (GetConsoleScreenBufferInfo(h, out i)) for (int y = 0; y <= i.cy; y++) { var b = new StringBuilder(i.w + 1); uint n; ReadConsoleOutputCharacter(h, b, (uint)i.w, (uint)(y << 16), out n); o.AppendLine(b.ToString(0, Math.Min(b.Length, (int)n)).TrimEnd()); }
  CloseHandle(h); FreeConsole(); return o.ToString(); } }
'@
$c = "$root\work_$Tag"; New-Item -ItemType Directory -Force $c | Out-Null; Remove-Item "$c\shot_*.png","$c\serial.txt","$c\flycast.log" -ErrorAction SilentlyContinue; Copy-Item "$root\flycast\emu.cfg" $c -Force
$p = Start-Process "$root\flycast\flycast.exe" -ArgumentList "`"$Image`"" -WorkingDirectory $c -PassThru; $null = $p.Handle; $r = @()
for ($i = 1; $i -le $Shots; $i++) { Start-Sleep -Milliseconds (1000 * $Seconds / $Shots); if ($p.HasExited) { $r += "exited $($p.ExitCode)"; break }; $r += [Cap]::Shot($p.Id, "$c\shot_$i.png"); $t = [Cap]::Con($p.Id); if ($t.Length -gt 5) { [IO.File]::WriteAllText("$c\serial.txt", $t) } }
if (-not $p.HasExited) { Stop-Process -Id $p.Id }
[IO.File]::WriteAllLines("$c\result.txt", [string[]]$r)
