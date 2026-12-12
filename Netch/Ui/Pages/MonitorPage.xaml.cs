using System.Windows;
using System.Windows.Controls;
using Netch.Enums;
using WpfButton = System.Windows.Controls.Button;
using WpfOrientation = System.Windows.Controls.Orientation;

namespace Netch.Ui.Pages;

[Fody.ConfigureAwait(true)]
public partial class MonitorPage : System.Windows.Controls.UserControl, IPage, ITelemetryPage
{
    private readonly IAppBridge _bridge;
    private readonly TrafficHistory _traffic;
    private readonly StackPanel _actions;

    public MonitorPage(IAppBridge bridge, TrafficHistory traffic)
    {
        _bridge = bridge;
        _traffic = traffic;
        InitializeComponent();
        traffic.Updated += (_, _) =>
        {
            if (IsVisible)
                ShowTraffic();
        };

        var dnsBtn = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Clean DNS Cache"), Tag = UiKit.GlyphDns };
        dnsBtn.Click += (_, _) => _bridge.CleanDnsCache();
        _actions = new StackPanel { Orientation = WpfOrientation.Horizontal, Children = { dnsBtn } };
    }

    public string Title => TrExtension.Tr("Network Monitor");

    public string Subtitle => TrExtension.Tr("Live throughput and connection quality of the running session");

    public FrameworkElement? Actions => _actions;

    public void RefreshTelemetry()
    {
        Refresh();
    }

    public void Refresh()
    {
        var started = _bridge.State == State.Started;
        HttpValue.Text = started && UiKit.ValueOf(_bridge.HttpStatus) is var http && http != "—" ? http : "-- ms";
        NatValue.Text = started && UiKit.ValueOf(_bridge.NatStatus) is var nat && nat != "—" ? nat : "--";
        HttpValue.Foreground = NatValue.Foreground = UiKit.Brush(started ? "Text1" : "Text3");
        HttpButton.IsEnabled = NatButton.IsEnabled = started;

        PortsValue.Text = $"SOCKS5 {Global.Settings.Socks5LocalPort}  ·  HTTP {Global.Settings.HTTPLocalPort}";
        AddressValue.Text = $"Bind: {Global.Settings.LocalAddress}  ·  DNS: {Global.Settings.OutboundDNS}";

        var server = _bridge.CurrentServer;
        NodeValue.Text = server?.Remarks is { Length: > 0 } r ? r : TrExtension.Tr("No node selected");
        NodeMeta.Text = server == null ? string.Empty : $"{server.ConfigType} · {server.Address}:{server.Port} · {UiKit.DelayText(server.Delay)}";
        ModeValue.Text = _bridge.CurrentMode?.i18NRemark ?? "—";
        StateValue.Text = UiKit.ValueOf(_bridge.StatusLine);

        ShowTraffic();
    }

    private void ShowTraffic()
    {
        var live = _bridge.State == State.Started;
        var values = live ? _traffic.Rates : Array.Empty<double>();

        SpeedValue.Text = UiKit.Rate(live ? _traffic.Current : 0);
        UsedValue.Text = UiKit.Size(live ? _traffic.Total : 0);
        SpeedValue.Foreground = UsedValue.Foreground = UiKit.Brush(live ? "Text1" : "Text3");
        UptimeBadge.Text = _traffic.UptimeText;

        ChartEmpty.Visibility = values.Length < 2 ? Visibility.Visible : Visibility.Collapsed;
        var scalePeak = Sparkline.Draw(Line, Area, TipDot, Chart.ActualWidth, Chart.ActualHeight, values);
        PeakScaleLabel.Text = scalePeak > 0 ? UiKit.Rate(scalePeak) : string.Empty;
        NowValue.Text = UiKit.Rate(values.Length > 0 ? values[^1] : 0);
        PeakValue.Text = $"{UiKit.Rate(_traffic.Average)} / {UiKit.Rate(_traffic.Peak)}";
    }

    private void Chart_SizeChanged(object sender, SizeChangedEventArgs e)
    {
        ShowTraffic();
    }

    private void Http_Click(object sender, RoutedEventArgs e)
    {
        _bridge.TestHttp();
    }

    private void Nat_Click(object sender, RoutedEventArgs e)
    {
        _bridge.TestNat();
    }
}
