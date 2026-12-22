// Pip Guard's Bluetooth ears: listens to nearby Bluetooth adverts for a few seconds.
// pip-guard.ps1 compiles this with .NET's own C# compiler, because Windows PowerShell can't
// subscribe to the Windows Bluetooth events by itself. It only listens.
using System; using System.Collections.Generic; using Windows.Devices.Bluetooth.Advertisement;
namespace PipBle {
  public class Adv { public ulong Addr; public short Rssi; public string Name; public byte[] Raw; public bool Public; public DateTime Last; }
  public static class Listen {
    public static List<Adv> Run(int ms) {
      var seen = new Dictionary<ulong, Adv>(); var w = new BluetoothLEAdvertisementWatcher(); w.ScanningMode = BluetoothLEScanningMode.Active;
      w.Received += (s, a) => { lock (seen) {
        var raw = new List<byte>();
        foreach (var sec in a.Advertisement.DataSections) { var b = new byte[sec.Data.Length]; Windows.Storage.Streams.DataReader.FromBuffer(sec.Data).ReadBytes(b); raw.Add((byte)(b.Length + 1)); raw.Add(sec.DataType); raw.AddRange(b); }
        Adv old; if (!seen.TryGetValue(a.BluetoothAddress, out old) || raw.Count > old.Raw.Length) seen[a.BluetoothAddress] = new Adv { Addr = a.BluetoothAddress, Last = a.Timestamp.UtcDateTime, Rssi = a.RawSignalStrengthInDBm, Name = a.Advertisement.LocalName, Raw = raw.ToArray(), Public = a.BluetoothAddressType == Windows.Devices.Bluetooth.BluetoothAddressType.Public };
        else { old.Last = a.Timestamp.UtcDateTime; old.Rssi = a.RawSignalStrengthInDBm; }   // keep the fullest advert, but the latest time and signal
      } };
      w.Start(); System.Threading.Thread.Sleep(ms); w.Stop();
      lock (seen) return new List<Adv>(seen.Values);
    }
  }
}
