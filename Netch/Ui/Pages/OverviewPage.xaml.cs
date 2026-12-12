using System.Windows;
using System.Windows.Controls;
using Microsoft.VisualStudio.Threading;
using Netch.Enums;
using Netch.Models;
using Netch.Models.Modes;
using Netch.Utils;
using Brush = System.Windows.Media.Brush;
using WpfButton = System.Windows.Controls.Button;
using WpfClipboard = System.Windows.Clipboard;
using WpfContextMenu = System.Windows.Controls.ContextMenu;
using WpfHorizontalAlignment = System.Windows.HorizontalAlignment;
using WpfMenuItem = System.Windows.Controls.MenuItem;
using WpfOrientation = System.Windows.Controls.Orientation;

namespace Netch.Ui.Pages;

[Fody.ConfigureAwait(true)]
public partial class OverviewPage : System.Windows.Controls.UserControl, IPage, ITelemetryPage
{
    private readonly IAppBridge _bridge;
    private readonly ShellView _shell;
    private readonly TrafficHistory _traffic;
    private bool _updating;
    private string _serverKey = string.Empty;
    private string _modeKey = string.Empty;
    private string _subKey = string.Empty;
    private string _profileKey = string.Empty;

    public OverviewPage(IAppBridge bridge, ShellView shell, TrafficHistory traffic)
    {
        _bridge = bridge;
        _shell = shell;
        _traffic = traffic;
        InitializeComponent();
        traffic.Updated += (_, _) =>
        {
            if (IsVisible)
                ShowTraffic();
        };
        ThemeManager.Changed += (_, _) =>
        {
            _serverKey = string.Empty;
            _subKey = string.Empty;
            _profileKey = string.Empty;
        };
    }

    public string Title => TrExtension.Tr("Overview");

    public string Subtitle => TrExtension.Tr("Connection, current node and live status at a glance");

    public FrameworkElement? Actions => null;

    /// <summary>A server as the node picker shows it: region tag, name, coloured protocol badge, latency.</summary>
    public sealed record ServerPick(Server Server, string Region, string Name, string Type, Brush TypeBackground, Brush TypeForeground, string Delay, Brush DelayBrush)
    {
        public static ServerPick Of(Server s)
        {
            var type = ServerHelper.GetUtilByTypeName(s.ConfigType.ToString()).ShortName;
            var (bg, fg) = UiKit.ProtocolBrushes(type);
            var remark = string.IsNullOrWhiteSpace(s.Remarks) ? $"{s.Address}:{s.Port}" : s.Remarks;
            return new ServerPick(s,
                UiKit.ExtractRegion(remark),
                remark,
                type,
                bg,
                fg,
                UiKit.DelayText(s.Delay),
                UiKit.DelayBrush(s.Delay));
        }
    }

    public void RefreshTelemetry()
    {
        var state = _bridge.State;
        var started = state == State.Started;

        StatusText.Text = UiKit.ValueOf(_bridge.StatusLine);

        if (_bridge.CurrentServer is { } s)
        {
            var type = ServerHelper.GetUtilByTypeName(s.ConfigType.ToString()).ShortName;
            NodeMeta.Text = $"{s.ConfigType}  ·  {s.Address}:{s.Port}  ·  {UiKit.DelayText(s.Delay)}";
            EnginePill.Visibility = Visibility.Visible;
            EngineText.Text = _bridge.CurrentMode is { } m ? $"{type} · {m.Type}" : type;
        }
        else
        {
            NodeMeta.Text = TrExtension.Tr("No node selected");
            EnginePill.Visibility = Visibility.Collapsed;
        }

        HttpValue.Text = started && UiKit.ValueOf(_bridge.HttpStatus) is var http && http != "—" ? http : "-- ms";
        NatValue.Text = started && UiKit.ValueOf(_bridge.NatStatus) is var nat && nat != "—" ? nat : "--";
        HttpValue.Foreground = NatValue.Foreground = UiKit.Brush(started ? "Text1" : "Text3");
        TestHttpButton.IsEnabled = TestNatButton.IsEnabled = started;
        ShowTraffic();
    }

    public void Refresh()
    {
        _updating = true;
        try
        {
            var state = _bridge.State;
            var idle = state is State.Waiting or State.Stopped;
            var started = state == State.Started;

            (StateText.Text, StateText.Foreground) = state switch
            {
                State.Started => (TrExtension.Tr("Connected"), UiKit.Brush("Success")),
                State.Starting => (TrExtension.Tr("Connecting"), UiKit.Brush("Accent")),
                State.Stopping => (TrExtension.Tr("Disconnecting"), UiKit.Brush("Accent")),
                _ => (TrExtension.Tr("Not connected"), UiKit.Brush("Text1"))
            };

            StateDot.Fill = state switch
            {
                State.Started => UiKit.Brush("Success"),
                State.Starting or State.Stopping => UiKit.Brush("Accent"),
                _ => UiKit.Brush("Text3")
            };
            StateBadgeText.Text = state switch
            {
                State.Started => "ACCELERATING",
                State.Starting => "INITIALIZING",
                State.Stopping => "STOPPING",
                _ => "STANDBY"
            };
            StateBadgeText.Foreground = state == State.Started ? UiKit.Brush("Success") : UiKit.Brush("Text2");
            StatePill.Background = UiKit.Brush(started ? "SuccessSoft" : "Layer2");
            StatePill.BorderBrush = UiKit.Brush(started ? "SuccessBorder" : "Stroke");

            UptimePill.Visibility = started ? Visibility.Visible : Visibility.Collapsed;
            UptimeText.Text = _traffic.UptimeText;

            HeroGlow.Background = state switch
            {
                State.Started => UiKit.Brush("HeroGlowOn"),
                State.Starting or State.Stopping => UiKit.Brush("HeroGlowBusy"),
                _ => UiKit.Brush("HeroGlowOff")
            };
            HeroBorder.BorderBrush = UiKit.Brush(started ? "HeroStrokeConnected" : "HeroStroke");

            ConnectButton.Tag = state switch { State.Started => "on", State.Starting or State.Stopping => "busy", _ => "off" };
            (ConnectButton.Background, ConnectButton.Foreground) = state switch
            {
                State.Started => (UiKit.Brush("ConnectedGradient"), UiKit.Brush("OnAccent")),
                State.Starting or State.Stopping => (UiKit.Brush("AccentGradient"), UiKit.Brush("OnAccent")),
                _ => (UiKit.Brush("Layer2"), UiKit.Brush("IconMuted"))
            };
            ConnectButton.IsEnabled = !_bridge.IsBusy;
            ConnectCaption.Text = started ? TrExtension.Tr("Disconnect") : _bridge.IsBusy ? "…" : TrExtension.Tr("Connect");
            ConnectCaption.Foreground = UiKit.Brush(started ? "Success" : "Text2");

            var serverKey = string.Join("|", _bridge.Servers.Select(x => $"{x.Remarks}:{x.Address}:{x.Port}:{x.ConfigType}:{x.Delay}"));
            if (!ServerSelect.IsDropDownOpen && serverKey != _serverKey)
            {
                _serverKey = serverKey;
                var picks = _bridge.Servers.Select(ServerPick.Of).ToList();
                ServerSelect.ItemsSource = picks;
                ServerSelect.SelectedItem = picks.FirstOrDefault(p => ReferenceEquals(p.Server, _bridge.CurrentServer));
            }
            else if (ServerSelect.ItemsSource is IEnumerable<ServerPick> existingPicks)
            {
                var target = existingPicks.FirstOrDefault(p => ReferenceEquals(p.Server, _bridge.CurrentServer));
                if (!ReferenceEquals(ServerSelect.SelectedItem, target))
                    ServerSelect.SelectedItem = target;
            }
            ServerSelect.IsEnabled = idle;

            var modeKey = string.Join("|", _bridge.Modes.Select(m => $"{m.FullName}:{m.i18NRemark}"));
            if (!ModeSelect.IsDropDownOpen && modeKey != _modeKey)
            {
                _modeKey = modeKey;
                ModeSelect.ItemsSource = _bridge.Modes.ToList();
            }
            if (!ReferenceEquals(ModeSelect.SelectedItem, _bridge.CurrentMode))
                ModeSelect.SelectedItem = _bridge.CurrentMode;
            ModeSelect.IsEnabled = idle;

            QuickPingButton.IsEnabled = _bridge.CurrentServer != null;

            CopySocksButton.Content = $"SOCKS5 :{Global.Settings.Socks5LocalPort}";
            CopyHttpButton.Content = $"HTTP :{Global.Settings.HTTPLocalPort}";

            RefreshTelemetry();
            BuildSubscriptions();
            BuildProfiles(idle);
        }
        finally
        {
            _updating = false;
        }
    }

    private void ShowTraffic()
    {
        var live = _bridge.State == State.Started;
        SpeedValue.Text = UiKit.Rate(live ? _traffic.Current : 0);
        UsedValue.Text = UiKit.Size(live ? _traffic.Total : 0);
        PeakBadge.Text = live && _traffic.Peak > 0 ? $"MAX {UiKit.Rate(_traffic.Peak)}" : string.Empty;
        UptimeText.Text = _traffic.UptimeText;
        SpeedValue.Foreground = UsedValue.Foreground = UiKit.Brush(live ? "Text1" : "Text3");
        Sparkline.Draw(SparkLine, SparkArea, SparkDot, SparkHost.ActualWidth, SparkHost.ActualHeight, live ? _traffic.Rates : Array.Empty<double>());
    }

    private void Spark_SizeChanged(object sender, SizeChangedEventArgs e)
    {
        ShowTraffic();
    }

    private void BuildSubscriptions()
    {
        var subs = Global.Settings.Subscription;
        var subKey = $"{Global.Settings.Language}|" + string.Join("|", subs.Select(s => $"{s.Remark}:{s.Title}:{s.Upload}:{s.Download}:{s.Total}:{s.LastUpdate}:{Global.Settings.Server.Count(sv => sv.Group == s.Remark)}"));
        if (subKey == _subKey)
            return;

        _subKey = subKey;
        SubCountBadge.Text = string.Format(TrExtension.Tr("{0} subscriptions"), subs.Count);

        var cards = new List<UIElement>();
        if (subs.Count == 0)
        {
            var emptyBtn = new WpfButton
            {
                Style = (Style)FindResource("SlotButton"),
                Height = 58,
                Margin = new Thickness(6, 0, 6, 0),
                Tag = UiKit.GlyphAdd,
                Content = TrExtension.Tr("Manage Subscriptions")
            };
            emptyBtn.Click += (_, _) => _bridge.ManageSubscriptions();
            cards.Add(emptyBtn);
            SubCards.ItemsSource = cards;
            return;
        }

        foreach (var sub in subs.Take(6))
        {
            var count = Global.Settings.Server.Count(s => s.Group == sub.Remark);
            var stack = new StackPanel();
            var top = new Grid();
            top.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            top.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

            top.Children.Add(new TextBlock
            {
                Text = string.IsNullOrWhiteSpace(sub.Title) ? sub.Remark : sub.Title,
                Style = (Style)FindResource("Body"),
                FontWeight = FontWeights.SemiBold
            });
            var countBadge = new TextBlock
            {
                Text = $"{count} nodes",
                Style = (Style)FindResource("Mono"),
                FontSize = 11,
                Foreground = UiKit.Brush("Accent")
            };
            Grid.SetColumn(countBadge, 1);
            top.Children.Add(countBadge);
            stack.Children.Add(top);

            if (sub.Upload is { } u && sub.Download is { } d)
            {
                var used = u + d;
                var ratio = sub.Total is > 0 ? Math.Clamp((double)used / sub.Total.Value, 0, 1) : 0.15;
                var usageStr = sub.Total is { } t
                    ? $"{SubscriptionParser.FormatBytes(used)} / {SubscriptionParser.FormatBytes(t)}"
                    : $"{SubscriptionParser.FormatBytes(used)} / ∞";

                stack.Children.Add(new TextBlock
                {
                    Text = usageStr,
                    Style = (Style)FindResource("Mono"),
                    FontSize = 11,
                    Foreground = UiKit.Brush("Text2"),
                    Margin = new Thickness(0, 4, 0, 4)
                });
                stack.Children.Add(new Border
                {
                    Height = 4,
                    CornerRadius = new CornerRadius(2),
                    Background = UiKit.Brush("Layer3"),
                    Child = new Border
                    {
                        Height = 4,
                        CornerRadius = new CornerRadius(2),
                        HorizontalAlignment = WpfHorizontalAlignment.Left,
                        Width = Math.Max(8, 180 * ratio),
                        Background = UiKit.Brush(ratio > 0.85 ? "Danger" : "AccentGradient")
                    }
                });
            }
            else
            {
                var lastStr = sub.LastUpdate is { } last
                    ? $"{TrExtension.Tr("Last update")}: {DateTimeOffset.FromUnixTimeSeconds(last).LocalDateTime:MM-dd HH:mm}"
                    : sub.Link;
                stack.Children.Add(new TextBlock
                {
                    Text = lastStr,
                    Style = (Style)FindResource("Caption"),
                    FontSize = 11,
                    Margin = new Thickness(0, 4, 0, 0)
                });
            }

            var card = new WpfButton
            {
                Style = (Style)FindResource("CardButton"),
                Height = 68,
                Margin = new Thickness(6, 0, 6, 6),
                Padding = new Thickness(14, 0, 14, 0),
                Content = stack,
                ToolTip = TrExtension.Tr("Manage Subscriptions")
            };
            card.Click += (_, _) => _bridge.ManageSubscriptions();
            cards.Add(card);
        }

        SubCards.ItemsSource = cards;
    }

    private void BuildProfiles(bool idle)
    {
        var slots = _bridge.ProfileSlots;
        var canSave = _bridge.CurrentServer != null && _bridge.CurrentMode != null;
        var profileKey = $"{Global.Settings.Language}:{idle}:{canSave}:" + string.Join("|", slots.Select(p => p == null ? "_" : $"{p.Index}:{p.ProfileName}:{p.ServerRemark}:{p.ModeRemark}"));
        if (profileKey == _profileKey)
            return;

        _profileKey = profileKey;
        var tiles = new List<UIElement>();
        for (var i = 0; i < slots.Count; i++)
        {
            var index = i;
            var profile = slots[i];

            if (profile == null)
            {
                var slot = new WpfButton
                {
                    Style = (Style)FindResource("SlotButton"),
                    Height = 62,
                    Margin = new Thickness(6, 0, 6, 6),
                    Tag = UiKit.GlyphAdd,
                    Content = $"{TrExtension.Tr("Profile")} #{i + 1} · {TrExtension.Tr("Save")}",
                    IsEnabled = _bridge.CurrentServer != null && _bridge.CurrentMode != null
                };
                slot.Click += (_, _) =>
                {
                    _bridge.SaveProfile(index, $"{_bridge.CurrentServer?.Remarks} / {_bridge.CurrentMode?.i18NRemark}");
                    ShellView.Current?.ShowToast(TrExtension.Tr("Saved to quick profile"));
                };
                tiles.Add(slot);
                continue;
            }

            var content = new StackPanel();
            content.Children.Add(new StackPanel
            {
                Orientation = WpfOrientation.Horizontal,
                Children =
                {
                    new TextBlock { Text = UiKit.GlyphStarFill, Style = (Style)FindResource("Icon"), FontSize = 13, Foreground = UiKit.Brush("Accent"), Margin = new Thickness(0, 0, 7, 0) },
                    new TextBlock { Text = profile.ProfileName is { Length: > 0 } n ? n : TrExtension.Tr("Profile") + $" {i + 1}", Style = (Style)FindResource("Body"), FontWeight = FontWeights.SemiBold }
                }
            });
            content.Children.Add(new TextBlock
            {
                Text = $"{profile.ServerRemark} · {profile.ModeRemark}",
                Style = (Style)FindResource("Caption"),
                FontSize = 11.5,
                Margin = new Thickness(20, 2, 0, 0)
            });

            var tile = new WpfButton
            {
                Style = (Style)FindResource("CardButton"),
                Height = 62,
                Margin = new Thickness(6, 0, 6, 6),
                Padding = new Thickness(14, 0, 14, 0),
                Content = content,
                ToolTip = TrExtension.Tr("Connect with this profile")
            };
            tile.Click += (_, _) => _bridge.ActivateProfile(index);

            var save = new WpfMenuItem { Header = TrExtension.Tr("Save current node and mode here"), Tag = UiKit.GlyphAdd, IsEnabled = idle };
            save.Click += (_, _) =>
            {
                _bridge.SaveProfile(index, $"{_bridge.CurrentServer?.Remarks} / {_bridge.CurrentMode?.i18NRemark}");
                ShellView.Current?.ShowToast(TrExtension.Tr("Saved to quick profile"));
            };
            var clear = new WpfMenuItem { Header = TrExtension.Tr("Clear"), Tag = UiKit.GlyphDelete };
            clear.Click += (_, _) =>
            {
                _bridge.ClearProfile(index);
                ShellView.Current?.ShowToast(TrExtension.Tr("Quick profile cleared"));
            };
            tile.ContextMenu = new WpfContextMenu { Items = { save, clear } };
            tiles.Add(tile);
        }

        Profiles.ItemsSource = tiles;
    }

    private void Connect_Click(object sender, RoutedEventArgs e)
    {
        _bridge.ToggleConnection();
    }

    private void ServerSelect_Changed(object sender, SelectionChangedEventArgs e)
    {
        if (!_updating && ServerSelect.SelectedItem is ServerPick pick)
            _bridge.CurrentServer = pick.Server;
    }

    private void ModeSelect_Changed(object sender, SelectionChangedEventArgs e)
    {
        if (!_updating && ModeSelect.SelectedItem is Mode mode)
            _bridge.CurrentMode = mode;
    }

    private void BrowseNodes_Click(object sender, RoutedEventArgs e)
    {
        _shell.Navigate("nodes");
    }

    private void BrowseModes_Click(object sender, RoutedEventArgs e)
    {
        _shell.Navigate("modes");
    }

    private void QuickPing_Click(object sender, RoutedEventArgs e)
    {
        if (_bridge.CurrentServer is { } current)
        {
            _bridge.TestServersAsync(new[] { current }).Forget();
            ShellView.Current?.ShowToast(TrExtension.Tr("Testing"));
        }
    }

    private void CopySocks_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            WpfClipboard.SetText($"127.0.0.1:{Global.Settings.Socks5LocalPort}");
            ShellView.Current?.ShowToast($"SOCKS5 127.0.0.1:{Global.Settings.Socks5LocalPort}");
        }
        catch
        {
            // ignore
        }
    }

    private void CopyHttp_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            WpfClipboard.SetText($"127.0.0.1:{Global.Settings.HTTPLocalPort}");
            ShellView.Current?.ShowToast($"HTTP 127.0.0.1:{Global.Settings.HTTPLocalPort}");
        }
        catch
        {
            // ignore
        }
    }

    private void SyncSubs_Click(object sender, RoutedEventArgs e)
    {
        _bridge.UpdateSubscriptions(false);
    }

    private void ManageSubs_Click(object sender, RoutedEventArgs e)
    {
        _bridge.ManageSubscriptions();
    }

    private void TestHttp_Click(object sender, RoutedEventArgs e)
    {
        _bridge.TestHttp();
    }

    private void TestNat_Click(object sender, RoutedEventArgs e)
    {
        _bridge.TestNat();
    }
}
