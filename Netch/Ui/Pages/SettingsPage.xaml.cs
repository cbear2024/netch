using System.Windows;
using System.Windows.Controls;
using Microsoft.VisualStudio.Threading;
using Netch.Controllers;
using Netch.Enums;
using Netch.Utils;
using WpfButton = System.Windows.Controls.Button;
using WpfCheckBox = System.Windows.Controls.CheckBox;
using WpfComboBox = System.Windows.Controls.ComboBox;
using WpfHorizontalAlignment = System.Windows.HorizontalAlignment;
using WpfOrientation = System.Windows.Controls.Orientation;
using WpfRadioButton = System.Windows.Controls.RadioButton;
using WpfTextBox = System.Windows.Controls.TextBox;

namespace Netch.Ui.Pages;

/// <summary>
///     Interactive modern Settings hub: live theme &amp; language switching, inline toggle switches,
///     editable network/DNS parameters, engine flags, and maintenance tools.
/// </summary>
[Fody.ConfigureAwait(true)]
public partial class SettingsPage : System.Windows.Controls.UserControl, IPage, ITelemetryPage
{
    private readonly IAppBridge _bridge;
    private readonly StackPanel _actions;
    private string _settingsKey = string.Empty;

    public SettingsPage(IAppBridge bridge)
    {
        _bridge = bridge;
        InitializeComponent();
        ThemeManager.Changed += (_, _) => _settingsKey = string.Empty;

        var advancedBtn = new WpfButton
        {
            Style = (Style)FindResource("SubtleButton"),
            Content = TrExtension.Tr("Open editor"),
            Tag = UiKit.GlyphSettings
        };
        advancedBtn.Click += (_, _) => _bridge.OpenSettings(0);

        _actions = new StackPanel { Orientation = WpfOrientation.Horizontal, Children = { advancedBtn } };
    }

    public string Title => TrExtension.Tr("Settings");

    public string Subtitle => TrExtension.Tr("Preferences, proxy engines, subscriptions and maintenance");

    public FrameworkElement? Actions => _actions;

    private static void SaveSettingsNow()
    {
        Configuration.SaveAsync().Forget();
        ShellView.Current?.ShowToast(TrExtension.Tr("Saved"));
    }

    public void RefreshTelemetry()
    {
    }

    public void Refresh()
    {
        var s = Global.Settings;
        var idle = _bridge.State is State.Waiting or State.Stopped;
        var key = $"{idle}|{s.Language}|{ThemeManager.OverrideMode}|{ThemeManager.IsDark}|{s.Subscription.Count}|{s.TUNTAP.BypassIPs.Count}|{s.LocalAddress}|{s.Socks5LocalPort}|{s.HTTPLocalPort}";
        if (key == _settingsKey)
            return;

        _settingsKey = key;
        Groups.Children.Clear();

        // 1. Appearance & Language
        Group("General",
            BuildAppearanceCard(s),
            BuildNetworkFieldsCard(s));

        // 2. Startup & Behavior Switches
        Group("Startup and exit",
            SwitchRow(UiKit.GlyphPower, "Run at startup", "Launch Netch automatically when Windows starts", s.RunAtStartup, v =>
            {
                s.RunAtStartup = v;
                Utils.Utils.RegisterNetchStartupItem();
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphPlay, "Start when opened", "Automatically connect to the selected node on launch", s.StartWhenOpened, v =>
            {
                s.StartWhenOpened = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphApp, "Minimize when started", "Minimize window to system tray after connecting", s.MinimizeWhenStarted, v =>
            {
                s.MinimizeWhenStarted = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphExit, "Exit when closed", "Quit Netch instead of minimizing to tray when closing the window", s.ExitWhenClosed, v =>
            {
                s.ExitWhenClosed = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphSync, "Update Servers when opened", "Automatically sync enabled subscriptions at startup", s.UpdateServersWhenOpened, v =>
            {
                s.UpdateServersWhenOpened = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphRefresh, "Check update when opened", "Check for new Netch releases at startup", s.CheckUpdateWhenOpened, v =>
            {
                s.CheckUpdateWhenOpened = v;
                SaveSettingsNow();
            }));

        // 3. Proxy Engines & Protocol Options
        Group("Proxy engines",
            SwitchRow(UiKit.GlyphSpeed, "Ping Protocol", "Use TCPing (on) instead of ICMPing (off) for latency tests", s.ServerTCPing, v =>
            {
                s.ServerTCPing = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphApp, "Handle child process", "Process mode automatically proxies child processes", s.Redirector.FilterParent, v =>
            {
                s.Redirector.FilterParent = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphDns, "Handle DNS (DNS hijacking)", "Redirect process DNS queries through the proxy", s.Redirector.FilterDNS, v =>
            {
                s.Redirector.FilterDNS = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphRoute, "Proxy DNS", "Route TUN/TAP adapter DNS queries through the proxy", s.TUNTAP.ProxyDNS, v =>
            {
                s.TUNTAP.ProxyDNS = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphCode, "Use Mux", "Enable V2Ray / Xray connection multiplexing by default", s.V2RayConfig.CoreBasicItem.MuxEnabled, v =>
            {
                s.V2RayConfig.CoreBasicItem.MuxEnabled = v;
                SaveSettingsNow();
            }),
            SwitchRow(UiKit.GlyphShield, "TLS AllowInsecure", "Allow self-signed certificates when connecting to TLS nodes", s.V2RayConfig.CoreBasicItem.DefAllowInsecure, v =>
            {
                s.V2RayConfig.CoreBasicItem.DefAllowInsecure = v;
                SaveSettingsNow();
            }),
            Row(UiKit.GlyphShield, "Global bypass IPs", Tags(V(string.Format(TrExtension.Tr("{0} entries"), s.TUNTAP.BypassIPs.Count))), () => _bridge.OpenGlobalBypassIPs()),
            Row(UiKit.GlyphTools, "Process mode defaults",
                Tags(T("TCP", s.Redirector.FilterTCP), T("UDP", s.Redirector.FilterUDP), T("DNS", s.Redirector.FilterDNS), V($"TUN {s.TUNTAP.Address}")),
                () => _bridge.OpenSettings(1)));

        // 4. Subscriptions
        Group("Subscriptions",
            Row(UiKit.GlyphSync, "Manage Subscriptions",
                Tags(V(string.Format(TrExtension.Tr("{0} subscriptions"), s.Subscription.Count)), T("Update when opened", s.UpdateServersWhenOpened)),
                () => _bridge.ManageSubscriptions()),
            Row(UiKit.GlyphRefresh, "Update Servers (No Proxy)", TrExtension.Tr("Download every enabled subscription directly"), () => _bridge.UpdateSubscriptions(false), idle),
            Row(UiKit.GlyphShield, "Update Servers (Use Proxy)", TrExtension.Tr("Download through the selected node"), () => _bridge.UpdateSubscriptions(true), idle));

        // 5. Maintenance
        Group("Maintenance",
            Row(UiKit.GlyphFolder, "Open Directory", Global.NetchDir, () => _bridge.OpenDirectory()),
            Row(UiKit.GlyphDns, "Clean DNS Cache", TrExtension.Tr("Flush the Windows DNS resolver cache"), () => _bridge.CleanDnsCache()),
            Row(UiKit.GlyphConsole, "Show/Hide Console", TrExtension.Tr("Show the core output console window"), () => _bridge.ToggleConsole()),
            Row(UiKit.GlyphDelete, "Uninstall NF Service", TrExtension.Tr("Remove the process-mode driver service"), () => _bridge.UninstallService(), idle),
            Row(UiKit.GlyphShield, "Remove Netch Firewall Rules", TrExtension.Tr("Delete the firewall rules Netch created"), () => _bridge.RemoveFirewallRules()));

        // 6. About
        Group("About",
            Row(UiKit.GlyphSync, "Check for update", $"Netch {UpdateChecker.Version}", () => _bridge.CheckForUpdate()),
            Row(UiKit.GlyphInfo, "About", UpdateChecker.Copyright, () => _bridge.OpenAbout()),
            Row(UiKit.GlyphHelp, "FAQ", "docs.netch.org", () => _bridge.OpenUrl("https://docs.netch.org")),
            LinksRow(),
            Row(UiKit.GlyphExit, "Exit", TrExtension.Tr("Quit Netch completely"), () => _bridge.Exit(), danger: true));
    }

    private FrameworkElement BuildAppearanceCard(Models.Setting s)
    {
        var grid = new Grid();
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(24) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });

        // Left: Theme Mode Segmented Control
        var themeRow = new DockPanel();
        var themeInfo = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
        themeInfo.Children.Add(new TextBlock { Text = TrExtension.Tr("Theme"), Style = (Style)FindResource("Body"), FontWeight = FontWeights.SemiBold });
        themeInfo.Children.Add(new TextBlock { Text = TrExtension.Tr("Switch between Dark, Light and System appearance"), Style = (Style)FindResource("Caption"), Margin = new Thickness(0, 2, 0, 0) });

        var segTray = new Border { Style = (Style)FindResource("SegmentTray"), HorizontalAlignment = WpfHorizontalAlignment.Right };
        var segPanel = new StackPanel { Orientation = WpfOrientation.Horizontal };

        var rbAuto = new WpfRadioButton { Style = (Style)FindResource("Segment"), GroupName = "theme-pref", Content = "Auto", IsChecked = ThemeManager.OverrideMode == null };
        var rbDark = new WpfRadioButton { Style = (Style)FindResource("Segment"), GroupName = "theme-pref", Content = "Dark", IsChecked = ThemeManager.OverrideMode == true };
        var rbLight = new WpfRadioButton { Style = (Style)FindResource("Segment"), GroupName = "theme-pref", Content = "Light", IsChecked = ThemeManager.OverrideMode == false };

        rbAuto.Checked += (_, _) => ThemeManager.SetOverride(null);
        rbDark.Checked += (_, _) => ThemeManager.SetOverride(true);
        rbLight.Checked += (_, _) => ThemeManager.SetOverride(false);

        segPanel.Children.Add(rbAuto);
        segPanel.Children.Add(rbDark);
        segPanel.Children.Add(rbLight);
        segTray.Child = segPanel;
        DockPanel.SetDock(segTray, Dock.Right);
        themeRow.Children.Add(segTray);
        themeRow.Children.Add(themeInfo);
        grid.Children.Add(themeRow);

        // Right: Language Selector
        var langRow = new DockPanel();
        var langInfo = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
        langInfo.Children.Add(new TextBlock { Text = TrExtension.Tr("Language"), Style = (Style)FindResource("Body"), FontWeight = FontWeights.SemiBold });
        langInfo.Children.Add(new TextBlock { Text = TrExtension.Tr("Interface display language"), Style = (Style)FindResource("Caption"), Margin = new Thickness(0, 2, 0, 0) });

        var langCombo = new WpfComboBox
        {
            Style = (Style)FindResource("Select"),
            Width = 150,
            VerticalAlignment = VerticalAlignment.Center,
            ItemsSource = i18N.GetTranslateList(),
            SelectedItem = s.Language
        };
        langCombo.SelectionChanged += (_, _) =>
        {
            if (langCombo.SelectedItem is string selected && selected != s.Language)
            {
                _bridge.ApplyLanguage(selected);
                SaveSettingsNow();
            }
        };
        DockPanel.SetDock(langCombo, Dock.Right);
        langRow.Children.Add(langCombo);
        langRow.Children.Add(langInfo);
        Grid.SetColumn(langRow, 2);
        grid.Children.Add(langRow);

        return new Border
        {
            Style = (Style)FindResource("Card"),
            Padding = new Thickness(18, 14, 18, 14),
            Margin = new Thickness(0, 0, 0, 8),
            Child = grid
        };
    }

    private FrameworkElement BuildNetworkFieldsCard(Models.Setting s)
    {
        var stack = new StackPanel();

        var topRow = new Grid { Margin = new Thickness(0, 0, 0, 12) };
        topRow.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        topRow.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var headerText = new StackPanel();
        headerText.Children.Add(new TextBlock { Text = TrExtension.Tr("Local ports") + " & DNS", Style = (Style)FindResource("Body"), FontWeight = FontWeights.SemiBold });
        headerText.Children.Add(new TextBlock { Text = TrExtension.Tr("Configure local SOCKS5/HTTP ports, LAN sharing, and DNS servers"), Style = (Style)FindResource("Caption"), Margin = new Thickness(0, 2, 0, 0) });
        topRow.Children.Add(headerText);

        var lanCheck = new WpfCheckBox
        {
            Style = (Style)FindResource("Switch"),
            Content = TrExtension.Tr("Allow other Devices to connect"),
            IsChecked = s.LocalAddress == "0.0.0.0"
        };
        lanCheck.Click += (_, _) =>
        {
            s.LocalAddress = lanCheck.IsChecked == true ? "0.0.0.0" : "127.0.0.1";
            SaveSettingsNow();
        };
        Grid.SetColumn(lanCheck, 1);
        topRow.Children.Add(lanCheck);
        stack.Children.Add(topRow);

        var fieldsGrid = new Grid();
        for (var c = 0; c < 5; c++)
        {
            fieldsGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
            if (c < 4)
                fieldsGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(10) });
        }
        fieldsGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(10) });
        fieldsGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        WpfTextBox FieldCol(int col, string label, string initial)
        {
            var cell = new StackPanel();
            cell.Children.Add(new TextBlock { Text = label, Style = (Style)FindResource("Overline"), FontSize = 10, Margin = new Thickness(0, 0, 0, 4) });
            var box = new WpfTextBox { Style = (Style)FindResource("Field"), Text = initial };
            cell.Children.Add(box);
            Grid.SetColumn(cell, col);
            fieldsGrid.Children.Add(cell);
            return box;
        }

        var socksBox = FieldCol(0, "SOCKS5 PORT", s.Socks5LocalPort.ToString());
        var httpBox = FieldCol(2, "HTTP PORT", s.HTTPLocalPort.ToString());
        var outDnsBox = FieldCol(4, TrExtension.Tr("Outbound DNS"), s.OutboundDNS);
        var chinaDnsBox = FieldCol(6, TrExtension.Tr("China DNS"), s.AioDNS.ChinaDNS);
        var profileCountBox = FieldCol(8, TrExtension.Tr("Profile Count"), s.ProfileCount.ToString());

        var saveBtn = new WpfButton
        {
            Style = (Style)FindResource("AccentButton"),
            Content = TrExtension.Tr("Save"),
            Tag = UiKit.GlyphSave,
            VerticalAlignment = VerticalAlignment.Bottom
        };
        saveBtn.Click += (_, _) =>
        {
            if (ushort.TryParse(socksBox.Text.Trim(), out var socksPort))
                s.Socks5LocalPort = socksPort;
            if (ushort.TryParse(httpBox.Text.Trim(), out var httpPort))
                s.HTTPLocalPort = httpPort;
            if (!string.IsNullOrWhiteSpace(outDnsBox.Text))
                s.OutboundDNS = outDnsBox.Text.Trim();
            if (!string.IsNullOrWhiteSpace(chinaDnsBox.Text))
                s.AioDNS.ChinaDNS = chinaDnsBox.Text.Trim();
            if (int.TryParse(profileCountBox.Text.Trim(), out var pCount) && pCount >= 0 && pCount <= 20)
            {
                s.ProfileCount = pCount;
                _bridge.RefreshProfiles();
            }

            SaveSettingsNow();
        };
        Grid.SetColumn(saveBtn, 10);
        fieldsGrid.Children.Add(saveBtn);
        stack.Children.Add(fieldsGrid);

        return new Border
        {
            Style = (Style)FindResource("Card"),
            Padding = new Thickness(18, 14, 18, 14),
            Margin = new Thickness(0, 0, 0, 8),
            Child = stack
        };
    }

    private FrameworkElement SwitchRow(string glyph, string title, string subtitle, bool initial, Action<bool> onToggled)
    {
        var grid = new Grid();
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var icon = new Border
        {
            Width = 34, Height = 34, CornerRadius = new CornerRadius(8),
            Background = UiKit.Brush("Layer2"),
            VerticalAlignment = VerticalAlignment.Center,
            Child = new TextBlock { Text = glyph, Style = (Style)FindResource("Icon"), FontSize = 15, HorizontalAlignment = WpfHorizontalAlignment.Center }
        };
        grid.Children.Add(icon);

        var texts = new StackPanel { Margin = new Thickness(14, 0, 14, 0), VerticalAlignment = VerticalAlignment.Center };
        texts.Children.Add(new TextBlock { Text = TrExtension.Tr(title), Style = (Style)FindResource("Body"), FontWeight = FontWeights.Medium });
        texts.Children.Add(new TextBlock { Text = TrExtension.Tr(subtitle), Style = (Style)FindResource("Caption"), Margin = new Thickness(0, 2, 0, 0) });
        Grid.SetColumn(texts, 1);
        grid.Children.Add(texts);

        var toggle = new WpfCheckBox
        {
            Style = (Style)FindResource("Switch"),
            IsChecked = initial,
            VerticalAlignment = VerticalAlignment.Center
        };
        toggle.Click += (_, _) => onToggled(toggle.IsChecked == true);
        Grid.SetColumn(toggle, 2);
        grid.Children.Add(toggle);

        return new Border
        {
            Style = (Style)FindResource("Card"),
            Padding = new Thickness(18, 12, 18, 12),
            Margin = new Thickness(0, 0, 0, 6),
            Child = grid
        };
    }

    private void Group(string title, params FrameworkElement[] rows)
    {
        Groups.Children.Add(new TextBlock
        {
            Text = TrExtension.Tr(title),
            Style = (Style)FindResource("SectionTitle"),
            Margin = new Thickness(0, Groups.Children.Count == 0 ? 0 : 22, 0, 8)
        });

        var stack = new StackPanel();
        foreach (var row in rows)
            stack.Children.Add(row);

        Groups.Children.Add(stack);
    }

    private sealed record TagSpec(string Text, bool? On);

    private static TagSpec T(string label, bool on) => new(TrExtension.Tr(label), on);

    private static TagSpec V(string value) => new(value, null);

    private static TagSpec[] Tags(params TagSpec[] tags) => tags;

    private FrameworkElement TagRow(TagSpec[] tags)
    {
        var panel = new WrapPanel { Margin = new Thickness(0, 4, 0, 0) };
        foreach (var tag in tags)
        {
            var text = new TextBlock
            {
                Text = tag.Text,
                Style = (Style)FindResource(tag.On == null ? "Mono" : "BadgeText"),
                FontSize = 11,
                Foreground = UiKit.Brush(tag.On switch { true => "Accent", false => "IconMuted", null => "Text2" })
            };
            panel.Children.Add(new Border
            {
                Style = (Style)FindResource(tag.On switch { true => "TagOn", false => "TagOff", null => "TagValue" }),
                Child = text
            });
        }

        return panel;
    }

    private FrameworkElement Row(string glyph, string title, TagSpec[] tags, Action open, bool enabled = true)
    {
        return Row(glyph, title, null, open, enabled, false, TagRow(tags));
    }

    private FrameworkElement Row(string glyph, string title, string? value, Action open, bool enabled = true, bool danger = false, FrameworkElement? detail = null)
    {
        var grid = new Grid();
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var icon = new Border
        {
            Width = 34, Height = 34, CornerRadius = new CornerRadius(8),
            Background = UiKit.Brush(danger ? "DangerSoft" : "Layer2"),
            VerticalAlignment = VerticalAlignment.Center,
            Child = new TextBlock
            {
                Text = glyph, Style = (Style)FindResource("Icon"), FontSize = 15,
                Foreground = UiKit.Brush(danger ? "Danger" : "Text2"),
                HorizontalAlignment = WpfHorizontalAlignment.Center
            }
        };
        grid.Children.Add(icon);

        var texts = new StackPanel { Margin = new Thickness(14, 0, 14, 0), VerticalAlignment = VerticalAlignment.Center };
        texts.Children.Add(new TextBlock { Text = TrExtension.Tr(title), Style = (Style)FindResource("Body"), FontWeight = FontWeights.Medium, Foreground = UiKit.Brush(danger ? "Danger" : "Text1") });
        texts.Children.Add(detail ?? new TextBlock { Text = value, Style = (Style)FindResource("Caption"), Margin = new Thickness(0, 2, 0, 0) });
        Grid.SetColumn(texts, 1);
        grid.Children.Add(texts);

        var chevron = new TextBlock { Text = UiKit.GlyphChevronRight, Style = (Style)FindResource("Icon"), FontSize = 12, Foreground = UiKit.Brush("Text3") };
        Grid.SetColumn(chevron, 2);
        grid.Children.Add(chevron);

        var button = new WpfButton
        {
            Style = (Style)FindResource("CardButton"),
            MinHeight = 62,
            Padding = new Thickness(18, 12, 18, 12),
            Margin = new Thickness(0, 0, 0, 6),
            Content = grid,
            IsEnabled = enabled
        };
        button.Click += (_, _) => open();
        return button;
    }

    private FrameworkElement LinksRow()
    {
        var links = new WrapPanel { Margin = new Thickness(30, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center };
        foreach (var (name, url) in new[]
                 {
                     ("V2Ray", "https://github.com/v2fly/v2ray-core"), ("Xray", "https://github.com/XTLS/Xray-core"),
                     ("tun2socks", "https://github.com/xjasonlyu/tun2socks"), ("WinTUN", "https://www.wintun.net"),
                     ("pcap2socks", "https://github.com/zhxie/pcap2socks"), ("Netch", UpdateChecker.ProjectUrl)
                 })
        {
            var link = new WpfButton { Style = (Style)FindResource("GhostButton"), Content = name, Tag = UiKit.GlyphLink, Height = 28, Padding = new Thickness(8, 0, 8, 0) };
            link.Click += (_, _) => _bridge.OpenUrl(url);
            links.Children.Add(link);
        }

        return new Border
        {
            Style = (Style)FindResource("Card"),
            Padding = new Thickness(18, 12, 18, 12),
            Margin = new Thickness(0, 0, 0, 6),
            Child = new DockPanel
            {
                Children =
                {
                    new StackPanel
                    {
                        Orientation = WpfOrientation.Horizontal,
                        Children =
                        {
                            new Border
                            {
                                Width = 34, Height = 34, CornerRadius = new CornerRadius(8), Background = UiKit.Brush("Layer2"),
                                Child = new TextBlock { Text = UiKit.GlyphGlobe, Style = (Style)FindResource("Icon"), FontSize = 15, HorizontalAlignment = WpfHorizontalAlignment.Center }
                            },
                            new TextBlock { Text = TrExtension.Tr("Project websites"), Style = (Style)FindResource("Body"), FontWeight = FontWeights.Medium, Margin = new Thickness(14, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center }
                        }
                    },
                    links
                }
            }
        };
    }
}
