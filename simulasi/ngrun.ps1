param(
  [Parameter(Mandatory=$true)][string]$Netlist,
  [string]$CmdFile = "",
  [string]$OutFile = "",
  [string]$KiCadBin = "D:\KiCad\bin"
)
# Jalankan netlist SPICE dengan ngspice.dll bawaan KiCad (shared API), cetak output konsol ngspice.
# KiCad di lokasi lain: -KiCadBin "C:\Program Files\KiCad\9.0\bin"
$env:PATH = $KiCadBin + ";" + $env:PATH
$src = @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class Ng {
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] public delegate int SendChar(IntPtr s, int id, IntPtr u);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] public delegate int SendStat(IntPtr s, int id, IntPtr u);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] public delegate int ControlledExit(int status, bool unload, bool quit, int id, IntPtr u);
  [DllImport("ngspice.dll", CallingConvention=CallingConvention.Cdecl)] public static extern int ngSpice_Init(SendChar a, SendStat b, ControlledExit c, IntPtr d, IntPtr e, IntPtr f, IntPtr u);
  [DllImport("ngspice.dll", CallingConvention=CallingConvention.Cdecl)] public static extern int ngSpice_Command(string cmd);
  public static StringBuilder Out = new StringBuilder();
  static SendChar sc = (s, id, u) => { string t = Marshal.PtrToStringAnsi(s); if (t.StartsWith("stdout ")) t = t.Substring(7); else if (t.StartsWith("stderr ")) t = "[err] " + t.Substring(7); Out.AppendLine(t); return 0; };
  static SendStat ss = (s, id, u) => 0;
  static ControlledExit ce = (st, un, q, id, u) => 0;
  public static void Init() { ngSpice_Init(sc, ss, ce, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero); }
}
"@
Add-Type -TypeDefinition $src -Language CSharp
[Ng]::Init() | Out-Null
$nl = (Resolve-Path $Netlist).Path -replace '\\','/'
[Ng]::ngSpice_Command("source $nl") | Out-Null
if ($CmdFile) { $Commands = Get-Content $CmdFile } else { $Commands = @() }
foreach ($c in $Commands) { [Ng]::ngSpice_Command($c) | Out-Null }
$txt = [Ng]::Out.ToString()
if ($OutFile) { $txt | Out-File -Encoding utf8 $OutFile }
$txt
