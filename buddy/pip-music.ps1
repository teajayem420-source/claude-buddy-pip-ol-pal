# Pip's music ears (Pip menu > Rock out to Spotify, off unless you switch it on).
# Looks only at this PC: Spotify's window title (it shows "Artist - Song" while playing)
# and how loud Spotify's own sound is right now, from Windows' volume meters.
# Nothing is sent anywhere, and nothing about your Spotify account is used.
if (-not ('PipMusic.Meter' -as [type])) { try {   # if the meter can't load, Pip dances to his own beat instead
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
namespace PipMusic {
  [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class DeviceList { }
  [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IDeviceList {
    [PreserveSig] int EnumAudioEndpoints(int flow, int state, out IDevices devices);
  }
  [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IDevices {
    [PreserveSig] int GetCount(out int count);
    [PreserveSig] int Item(int index, out IDevice device);
  }
  [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IDevice {
    [PreserveSig] int Activate(ref Guid iid, int context, IntPtr unused, [MarshalAs(UnmanagedType.IUnknown)] out object result);
  }
  [ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface ISessions {
    int Unused1(); int Unused2();
    [PreserveSig] int GetSessionEnumerator(out ISessionList list);
  }
  [ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface ISessionList {
    [PreserveSig] int GetCount(out int count);
    [PreserveSig] int GetSession(int index, out ISession session);
  }
  [ComImport, Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface ISession {
    int Unused1(); int Unused2(); int Unused3(); int Unused4(); int Unused5(); int Unused6(); int Unused7(); int Unused8(); int Unused9();
    int Unused10(); int Unused11();
    [PreserveSig] int GetProcessId(out uint id);
  }
  [ComImport, Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface ILevel {
    [PreserveSig] int GetPeakValue(out float level);
  }
  public static class Meter {
    static List<object> meters = new List<object>();
    static void Free(object o) { if (o != null && Marshal.IsComObject(o)) Marshal.ReleaseComObject(o); }

    // Finds these programs' sound on every speaker or headset in use (slow: call it every few seconds).
    public static int Find(int[] ids) {
      foreach (object m in meters) Free(m);
      meters.Clear();
      object devices = null; IDevices all = null;
      try {
        devices = new DeviceList();
        if (((IDeviceList)devices).EnumAudioEndpoints(0, 1, out all) != 0) return 0;   // playback devices that are on
        int nd; all.GetCount(out nd);
        for (int d = 0; d < nd; d++) {
          IDevice dev = null; object sessions = null; ISessionList list = null;
          try {
            if (all.Item(d, out dev) != 0) continue;
            Guid iid = typeof(ISessions).GUID;
            if (dev.Activate(ref iid, 23, IntPtr.Zero, out sessions) != 0) continue;
            if (((ISessions)sessions).GetSessionEnumerator(out list) != 0) continue;
            int n; list.GetCount(out n);
            for (int i = 0; i < n; i++) {
              ISession s;
              if (list.GetSession(i, out s) != 0 || s == null) continue;
              uint id; bool keep = false;
              try { keep = s.GetProcessId(out id) == 0 && Array.IndexOf(ids, (int)id) >= 0 && s is ILevel; } catch { }
              if (keep) meters.Add(s); else Free(s);
            }
          } catch { }
          finally { Free(list); Free(sessions); Free(dev); }
        }
      } catch { }
      finally { Free(all); Free(devices); }
      return meters.Count;
    }

    // Loudest of them right now, 0 to 1 (fast: fine every frame). -1 if none was found.
    public static float Peak() {
      float best = -1;
      foreach (object m in meters) {
        try { float v; if (((ILevel)m).GetPeakValue(out v) == 0 && v > best) best = v; } catch { }
      }
      return best;
    }
  }
}
'@
} catch {} }

# What Spotify is doing: @{ ids = its process ids; song = 'Artist - Song' or '' when paused or hidden }
function Get-SpotifyState {
    $procs = @(Get-Process -Name Spotify -ErrorAction SilentlyContinue)
    $song = ''
    foreach ($p in $procs) {
        $t = [string]$p.MainWindowTitle
        if ($t -and $t -notmatch '^Spotify( Free| Premium)?$' -and $t -ne 'Advertisement') { $song = $t }
    }
    @{ ids = [int[]]@($procs | ForEach-Object { $_.Id }); song = $song }
}
