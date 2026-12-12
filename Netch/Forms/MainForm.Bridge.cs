using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Windows.Forms.Integration;
using Microsoft.VisualStudio.Threading;
using Netch.Controllers;
using Netch.Enums;
using Netch.Interfaces;
using Netch.Models;
using Netch.Models.Modes;
using Netch.Services;
using Netch.Ui;
using Netch.Utils;

namespace Netch.Forms;

/// <summary>
///     The new interface (WPF, <see cref="ShellView" />) sits on top of this window. The original controls stay in the
///     form, hidden, and keep holding the selection and state; every bridge member forwards to the handler the old
///     window used, so nothing about how Netch starts, stops, edits or saves changes.
/// </summary>
public partial class MainForm : IAppBridge
{
    private const int WmNcCalcSize = 0x0083;
    private const int WmNcHitTest = 0x0084;
    private const int WmEraseBkgnd = 0x0014;
    private const int WmNcLButtonDown = 0x00A1;
    private const int HtCaption = 2;
    private const int HtLeft = 10;
    private const int HtRight = 11;
    private const int HtTop = 12;
    private const int HtTopLeft = 13;
    private const int HtTopRight = 14;
    private const int HtBottom = 15;
    private const int HtBottomLeft = 16;
    private const int HtBottomRight = 17;
    private const int DwmwaWindowCornerPreference = 33;
    private const int DwmwcpRound = 2;
    private const uint MonitorDefaultToNearest = 2;

    private ElementHost? _shellHost;
    private FormWindowState _lastWindowState;

    private bool ModernShell => _shellHost != null;

    public event EventHandler? Changed;

    public event EventHandler? TelemetryChanged;

    public event EventHandler? WindowStateChanged;

    public event Action<ulong>? BandwidthSampled;

    public bool IsWindowMaximized => WindowState == FormWindowState.Maximized;

    private void RaiseChanged()
    {
        Changed?.Invoke(this, EventArgs.Empty);
    }

    private void RaiseTelemetryChanged()
    {
        TelemetryChanged?.Invoke(this, EventArgs.Empty);
    }

    /// <summary>Replaces the old layout with the new interface. Called once, from the constructor.</summary>
    private void InstallModernShell()
    {
        MenuStrip.Visible = false;
        StatusStrip.Visible = false;
        flowLayoutPanel1.Visible = false;

        DoubleBuffered = true;
        Padding = Padding.Empty;
        FormBorderStyle = FormBorderStyle.Sizable;
        MaximizeBox = true;
        MinimumSize = LogicalToDeviceUnits(new Size(1020, 660));
        ClientSize = LogicalToDeviceUnits(new Size(1260, 800));
        _lastWindowState = WindowState;

        _shellHost = new ElementHost { Dock = DockStyle.Fill, Child = new ShellView(this) };
        Controls.Add(_shellHost);
        _shellHost.BringToFront();

        HandleCreated += (_, _) => ApplyModernFrame();
        if (IsHandleCreated)
            ApplyModernFrame();

        SizeChanged += (_, _) =>
        {
            if (WindowState != _lastWindowState)
            {
                _lastWindowState = WindowState;
                WindowStateChanged?.Invoke(this, EventArgs.Empty);
            }
        };

        // Structural changes vs lightweight telemetry text updates.
        ServerComboBox.SelectedIndexChanged += (_, _) => RaiseChanged();
        ModeComboBox.SelectedIndexChanged += (_, _) => RaiseChanged();
        foreach (var label in new ToolStripItem[] { StatusLabel, HttpStatusLabel, NatTypeStatusLabel })
            label.TextChanged += (_, _) => RaiseTelemetryChanged();
    }

    private void ApplyModernFrame()
    {
        if (!IsHandleCreated)
            return;

        try
        {
            var corner = DwmwcpRound;
            _ = BridgeNativeMethods.DwmSetWindowAttribute(Handle, DwmwaWindowCornerPreference, ref corner, sizeof(int));
            var margins = new BridgeNativeMethods.Margins { Bottom = 1 };
            _ = BridgeNativeMethods.DwmExtendFrameIntoClientArea(Handle, ref margins);
            BridgeNativeMethods.SetWindowPos(Handle, IntPtr.Zero, 0, 0, 0, 0, 0x0027); // SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED
        }
        catch
        {
            // older Windows versions ignore DWM corner attributes
        }
    }

    protected override void WndProc(ref Message m)
    {
        if (ModernShell)
        {
            if (m.Msg == WmEraseBkgnd)
            {
                m.Result = (IntPtr)1;
                return;
            }

            if (m.Msg == WmNcCalcSize && m.WParam != IntPtr.Zero)
            {
                var p = Marshal.PtrToStructure<BridgeNativeMethods.NcCalcSizeParams>(m.LParam);
                if (BridgeNativeMethods.IsZoomed(Handle))
                {
                    var monitor = BridgeNativeMethods.MonitorFromWindow(Handle, MonitorDefaultToNearest);
                    var info = new BridgeNativeMethods.MonitorInfo { Size = Marshal.SizeOf<BridgeNativeMethods.MonitorInfo>() };
                    if (BridgeNativeMethods.GetMonitorInfo(monitor, ref info))
                    {
                        p.Rgrc0 = info.Work;
                        // Leave 1px room if taskbar is auto-hidden and Work == Monitor
                        if (info.Work.Bottom == info.Monitor.Bottom && info.Work.Top == info.Monitor.Top)
                            p.Rgrc0.Bottom -= 1;
                        Marshal.StructureToPtr(p, m.LParam, false);
                    }
                }

                m.Result = IntPtr.Zero;
                return;
            }

            if (m.Msg == WmNcHitTest && WindowState == FormWindowState.Normal)
            {
                var x = (short)(m.LParam.ToInt64() & 0xFFFF);
                var y = (short)((m.LParam.ToInt64() >> 16) & 0xFFFF);
                var border = LogicalToDeviceUnits(6);
                var rect = Bounds;

                var left = x < rect.Left + border;
                var right = x >= rect.Right - border;
                var top = y < rect.Top + border;
                var bottom = y >= rect.Bottom - border;

                if (top && left) { m.Result = (IntPtr)HtTopLeft; return; }
                if (top && right) { m.Result = (IntPtr)HtTopRight; return; }
                if (bottom && left) { m.Result = (IntPtr)HtBottomLeft; return; }
                if (bottom && right) { m.Result = (IntPtr)HtBottomRight; return; }
                if (left) { m.Result = (IntPtr)HtLeft; return; }
                if (right) { m.Result = (IntPtr)HtRight; return; }
                if (top) { m.Result = (IntPtr)HtTop; return; }
                if (bottom) { m.Result = (IntPtr)HtBottom; return; }
            }
        }

        base.WndProc(ref m);
    }

    #region State

    State IAppBridge.State => State;

    public bool IsBusy => State is State.Starting or State.Stopping;

    public string StatusLine => StatusLabel.Text ?? string.Empty;

    public string HttpStatus => HttpStatusLabel.Visible ? HttpStatusLabel.Text ?? string.Empty : string.Empty;

    public string NatStatus => NatTypeStatusLabel.Text ?? string.Empty;

    public string TrafficUsed => UsedBandwidthLabel.Visible ? UsedBandwidthLabel.Text ?? string.Empty : string.Empty;

    public string TrafficSpeed => DownloadSpeedLabel.Visible ? DownloadSpeedLabel.Text ?? string.Empty : string.Empty;

    #endregion

    #region Servers

    public IReadOnlyList<Server> Servers => Global.Settings.Server;

    public Server? CurrentServer
    {
        get => ServerComboBox.SelectedItem as Server;
        set
        {
            if (value == null || !IsWaiting())
                return;

            ServerComboBox.SelectedItem = value;
            ServerComboBox_SelectionChangeCommitted(ServerComboBox, EventArgs.Empty);
        }
    }

    public IReadOnlyList<IServerUtil> ServerTypes =>
        ServerHelper.ServerUtilDictionary.Values.OrderBy(i => i.Priority).Where(i => !string.IsNullOrEmpty(i.FullName)).ToList();

    public void AddServer(IServerUtil type)
    {
        AddServerToolStripMenuItem_Click(new ToolStripMenuItem { Tag = type }, EventArgs.Empty);
    }

    public void ImportServersFromClipboard()
    {
        ImportServersFromClipboardToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void EditServer(Server server)
    {
        var previous = ServerComboBox.SelectedItem;
        ServerComboBox.SelectedItem = server;
        EditServerPictureBox_Click(this, EventArgs.Empty);
        if (previous != null && Global.Settings.Server.Contains(previous))
            ServerComboBox.SelectedItem = previous;
    }

    public void DeleteServers(IReadOnlyCollection<Server> servers)
    {
        if (!IsWaiting())
            return;

        foreach (var server in servers.ToList())
        {
            ServerComboBox.SelectedItem = server;
            DeleteServerPictureBox_Click(this, EventArgs.Empty);
        }
    }

    public void CopyShareLink(Server server, bool netchLink)
    {
        try
        {
            Clipboard.SetText(netchLink ? ShareLink.GetNetchLink(server) : ShareLink.GetShareLink(server));
        }
        catch (Exception)
        {
            // same as the old copy button: clipboard failures are ignored
        }
    }

    public async Task TestServersAsync(IReadOnlyCollection<Server>? servers)
    {
        StatusText(i18N.Translate("Testing"));
        try
        {
            if (servers == null)
                await DelayTestHelper.PerformTestAsync(true);
            else
                await Task.WhenAll(servers.Select(s => s.PingAsync()));
        }
        finally
        {
            ServerComboBox.Invalidate();
            StatusText();
            RaiseChanged();
        }
    }

    public void ManageSubscriptions()
    {
        if (ShellView.Current != null)
        {
            ShellView.Current.OpenSubscriptionsModal();
            return;
        }

        ManageSubscriptionLinksToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void ReloadServers()
    {
        LoadServers();
    }

    public void ApplyLanguage(string language)
    {
        Global.Settings.Language = language;
        i18N.Load(Global.Settings.Language);
        TranslateControls();
        LoadModes();
        LoadProfiles();
        RaiseChanged();
    }

    public void RefreshProfiles()
    {
        LoadProfiles();
        RaiseChanged();
    }

    [SupportedOSPlatform("windows8.1")]
    public void UpdateSubscriptions(bool useProxy)
    {
        if (useProxy)
            UpdateServersToolStripMenuItem_UseProxy_Click(this, EventArgs.Empty);
        else
            UpdateServersFromSubscriptionLinksToolStripMenuItem_NoProxy_Click(this, EventArgs.Empty);
    }

    #endregion

    #region Modes

    public IReadOnlyList<Mode> Modes => Global.Modes;

    public Mode? CurrentMode
    {
        get => ModeComboBox.SelectedItem as Mode;
        set
        {
            if (value == null || !IsWaiting())
                return;

            ModeComboBox.SelectedItem = value;
            ModeComboBox_SelectionChangeCommitted(ModeComboBox, EventArgs.Empty);
        }
    }

    public void CreateProcessMode()
    {
        CreateProcessModeToolStripButton_Click(this, EventArgs.Empty);
    }

    public void CreateRouteMode()
    {
        createRouteTableModeToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void EditMode(Mode mode)
    {
        var previous = ModeComboBox.SelectedItem;
        ModeComboBox.SelectedItem = mode;
        EditModePictureBox_Click(this, EventArgs.Empty);
        if (previous != null && ModeComboBox.Items.Contains(previous))
            ModeComboBox.SelectedItem = previous;
    }

    public void DeleteMode(Mode mode)
    {
        if (!IsWaiting())
            return;

        ModeComboBox.SelectedItem = mode;
        DeleteModePictureBox_Click(this, EventArgs.Empty);
    }

    public void ReloadModes()
    {
        ReloadModesToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    #endregion

    #region Connection and profiles

    public void ToggleConnection()
    {
        if (ControlButton.Enabled)
            ControlButton.PerformClick();
    }

    public IReadOnlyList<Profile?> ProfileSlots =>
        Enumerable.Range(0, Global.Settings.ProfileCount).Select(i => Global.Settings.Profiles.SingleOrDefault(p => p.Index == i)).ToList();

    public void ActivateProfile(int index)
    {
        // The old handler treats Ctrl+click as "save" and Shift+click as "delete"; the new interface has its own
        // menu for those, so a modifier held while clicking must not trigger them by accident.
        if (ModifierKeys != Keys.None)
            return;

        if (index >= 0 && index < ProfileTable.Controls.Count && ProfileTable.Controls[index] is Button button)
            ProfileButton_Click(button, EventArgs.Empty);
    }

    /// <summary>Same as Ctrl+clicking a profile button in the old window.</summary>
    public void SaveProfile(int index, string name)
    {
        if (ServerComboBox.SelectedItem is not Server server)
        {
            MessageBoxX.Show(i18N.Translate("Please select a server first"));
            return;
        }

        if (ModeComboBox.SelectedItem is not Mode mode)
        {
            MessageBoxX.Show(i18N.Translate("Please select a mode first"));
            return;
        }

        Global.Settings.Profiles.RemoveAll(p => p.Index == index);
        Global.Settings.Profiles.Add(new Profile(server, mode, name, index));
        LoadProfiles();
    }

    /// <summary>Same as Shift+clicking a profile button in the old window.</summary>
    public void ClearProfile(int index)
    {
        Global.Settings.Profiles.RemoveAll(p => p.Index == index);
        LoadProfiles();
    }

    public void TestHttp()
    {
        if (State == State.Started)
            HttpConnectAsync().Forget();
    }

    public void TestNat()
    {
        if (State == State.Started)
            DiscoveryNatTypeAsync().Forget();
    }

    #endregion

    #region Tools and windows

    public void OpenSettings(int tab)
    {
        var oldSettings = Global.Settings.ShallowCopy();
        var form = new SettingForm();
        if (form.Controls.Find("TabControl", true).FirstOrDefault() is TabControl tabs && tab >= 0 && tab < tabs.TabCount)
            tabs.SelectedIndex = tab;

        form.ShowDialog(this);

        // the same follow-up as the old Settings button
        if (oldSettings.Language != Global.Settings.Language)
        {
            i18N.Load(Global.Settings.Language);
            TranslateControls();
            LoadModes();
            LoadProfiles();
        }

        if (oldSettings.DetectionTick != Global.Settings.DetectionTick)
            DelayTestHelper.UpdateTick(true);

        if (oldSettings.ProfileCount != Global.Settings.ProfileCount)
            LoadProfiles();

        RaiseChanged();
    }

    public void OpenGlobalBypassIPs()
    {
        new GlobalBypassIPForm().ShowDialog(this);
    }

    public void OpenAbout()
    {
        new AboutForm().ShowDialog(this);
    }

    public void CheckForUpdate()
    {
        CheckForUpdatesToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void OpenDirectory()
    {
        OpenDirectoryToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void CleanDnsCache()
    {
        CleanDNSCacheToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void UninstallService()
    {
        UninstallServiceToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void RemoveFirewallRules()
    {
        RemoveNetchFirewallRulesToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void ToggleConsole()
    {
        ShowHideConsoleToolStripMenuItem_Click(this, EventArgs.Empty);
    }

    public void OpenUrl(string url)
    {
        Utils.Utils.Open(url);
    }

    public void MinimizeWindow()
    {
        WindowState = FormWindowState.Minimized;
    }

    public void ToggleMaximizeWindow()
    {
        WindowState = WindowState == FormWindowState.Maximized ? FormWindowState.Normal : FormWindowState.Maximized;
    }

    public void CloseWindow()
    {
        Close();
    }

    public void BeginWindowDrag()
    {
        if (!IsHandleCreated)
            return;

        BridgeNativeMethods.ReleaseCapture();
        BridgeNativeMethods.SendMessage(Handle, WmNcLButtonDown, (IntPtr)HtCaption, IntPtr.Zero);
    }

    void IAppBridge.Exit()
    {
        Exit();
    }

    #endregion
}

internal static class BridgeNativeMethods
{
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect
    {
        public int Left, Top, Right, Bottom;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct NcCalcSizeParams
    {
        public Rect Rgrc0;
        public Rect Rgrc1;
        public Rect Rgrc2;
        public IntPtr Lppos;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct MonitorInfo
    {
        public int Size;
        public Rect Monitor;
        public Rect Work;
        public uint Flags;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Margins
    {
        public int Left, Right, Top, Bottom;
    }

    [DllImport("dwmapi.dll")]
    public static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);

    [DllImport("dwmapi.dll")]
    public static extern int DwmExtendFrameIntoClientArea(IntPtr hwnd, ref Margins margins);

    [DllImport("user32.dll")]
    public static extern bool SetWindowPos(IntPtr hWnd, IntPtr hWndInsertAfter, int X, int Y, int cx, int cy, uint uFlags);

    [DllImport("user32.dll")]
    public static extern bool IsZoomed(IntPtr hWnd);

    [DllImport("user32.dll")]
    public static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint dwFlags);

    [DllImport("user32.dll")]
    public static extern bool GetMonitorInfo(IntPtr hMonitor, ref MonitorInfo lpmi);

    [DllImport("user32.dll")]
    public static extern bool ReleaseCapture();

    [DllImport("user32.dll")]
    public static extern IntPtr SendMessage(IntPtr hWnd, int Msg, IntPtr wParam, IntPtr lParam);
}
