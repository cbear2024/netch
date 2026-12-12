using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;
using Microsoft.VisualStudio.Threading;
using Netch.Controllers;
using Netch.Enums;
using Netch.Models;
using Netch.Ui.Pages;
using Netch.Utils;
using WpfApplication = System.Windows.Application;
using WpfButton = System.Windows.Controls.Button;
using WpfCheckBox = System.Windows.Controls.CheckBox;
using WpfClipboard = System.Windows.Clipboard;
using WpfHorizontalAlignment = System.Windows.HorizontalAlignment;
using WpfKeyEventArgs = System.Windows.Input.KeyEventArgs;
using WpfOrientation = System.Windows.Controls.Orientation;
using WpfPoint = System.Windows.Point;
using WpfRadioButton = System.Windows.Controls.RadioButton;
using WpfTextBox = System.Windows.Controls.TextBox;

namespace Netch.Ui;

/// <summary>The shell of the modern interface: integrated window bar, sidebar navigation, header bar, page host, modal host, and toast system.</summary>
[Fody.ConfigureAwait(true)]
public partial class ShellView : System.Windows.Controls.UserControl
{
    private const int WmNcHitTest = 0x0084;
    private static readonly IntPtr HtTransparent = new(-1);

    private readonly IAppBridge _bridge;
    private readonly Dictionary<WpfRadioButton, Func<IPage>> _factories;
    private readonly Dictionary<WpfRadioButton, IPage> _pages = new();
    private readonly DispatcherTimer _coalesce;
    private readonly DispatcherTimer _telemetryCoalesce;
    private readonly DispatcherTimer _toastTimer;
    private Storyboard? _navPulse;
    private HwndSource? _hwndSource;
    private IPage? _current;

    static ShellView()
    {
        if (WpfApplication.Current == null)
            _ = new WpfApplication { ShutdownMode = ShutdownMode.OnExplicitShutdown };

        ThemeManager.Install();
    }

    public ShellView(IAppBridge bridge)
    {
        _bridge = bridge;
        InitializeComponent();

        Logo.Source = UiKit.AppLogo();
        VersionText.Text = $"v{UpdateChecker.Version}";

        Traffic = new TrafficHistory(bridge);
        Monitor = new MonitorPage(bridge, Traffic);
        _factories = new Dictionary<WpfRadioButton, Func<IPage>>
        {
            [NavOverview] = () => new OverviewPage(bridge, this, Traffic),
            [NavNodes] = () => new NodesPage(bridge),
            [NavModes] = () => new ModesPage(bridge, this),
            [NavRules] = () => new RulesPage(bridge),
            [NavMonitor] = () => Monitor,
            [NavLogs] = () => new LogsPage(),
            [NavSettings] = () => new SettingsPage(bridge)
        };

        _coalesce = new DispatcherTimer(DispatcherPriority.Background) { Interval = TimeSpan.FromMilliseconds(50) };
        _coalesce.Tick += (_, _) =>
        {
            _coalesce.Stop();
            RefreshChrome();
            if (_current != null)
            {
                PageTitle.Text = _current.Title;
                PageSubtitle.Text = _current.Subtitle;
                _current.Refresh();
            }
        };

        _telemetryCoalesce = new DispatcherTimer(DispatcherPriority.Background) { Interval = TimeSpan.FromMilliseconds(80) };
        _telemetryCoalesce.Tick += (_, _) =>
        {
            _telemetryCoalesce.Stop();
            RefreshChrome();
            if (_current is ITelemetryPage tp)
                tp.RefreshTelemetry();
            else
                _current?.Refresh();
        };

        bridge.Changed += (_, _) =>
        {
            _coalesce.Stop();
            _coalesce.Start();
        };

        bridge.TelemetryChanged += (_, _) =>
        {
            _telemetryCoalesce.Stop();
            _telemetryCoalesce.Start();
        };

        bridge.WindowStateChanged += (_, _) => UpdateWindowButtons();

        Traffic.Updated += (_, _) =>
        {
            NavSpeed.Text = _bridge.State == State.Started ? UiKit.Rate(Traffic.Current) : string.Empty;
        };

        ThemeManager.Changed += (_, _) =>
        {
            RefreshChrome();
            foreach (var page in _pages.Values)
                page.Refresh();
        };

        _toastTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2.5) };
        _toastTimer.Tick += (_, _) =>
        {
            _toastTimer.Stop();
            Animate(Toast, OpacityProperty, 0, 220);
            Animate(ToastShift, TranslateTransform.YProperty, 8, 220);
        };

        Loaded += (_, _) =>
        {
            if (_hwndSource == null && PresentationSource.FromVisual(this) is HwndSource src)
            {
                _hwndSource = src;
                _hwndSource.AddHook(WndProcHook);
            }
            UpdateWindowButtons();
        };

        Current = this;
        NavOverview.IsChecked = true;
        RefreshChrome();
        UpdateWindowButtons();
    }

    private IntPtr WndProcHook(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
    {
        if (msg == WmNcHitTest && !_bridge.IsWindowMaximized && ActualWidth > 0 && ActualHeight > 0)
        {
            var screenX = (short)(lParam.ToInt64() & 0xFFFF);
            var screenY = (short)((lParam.ToInt64() >> 16) & 0xFFFF);
            var pt = PointFromScreen(new WpfPoint(screenX, screenY));
            const double edge = 6.0;
            if (pt.X < edge || pt.Y < edge || pt.X > ActualWidth - edge || pt.Y > ActualHeight - edge)
            {
                handled = true;
                return HtTransparent;
            }
        }

        return IntPtr.Zero;
    }

    /// <summary>The shell on screen; pages use it for toasts and modals.</summary>
    internal static ShellView? Current { get; private set; }

    /// <summary>A short confirmation at the bottom of the page.</summary>
    public void ShowToast(string text, bool warning = false)
    {
        ToastText.Text = text;
        ToastGlyph.Text = warning ? UiKit.GlyphWarning : UiKit.GlyphCheck;
        ToastGlyph.Foreground = UiKit.Brush(warning ? "Warning" : "Success");
        Animate(Toast, OpacityProperty, 1, 160);
        Animate(ToastShift, TranslateTransform.YProperty, 0, 220);
        _toastTimer.Stop();
        _toastTimer.Start();
    }

    public void ShowModal(FrameworkElement content)
    {
        ModalHost.Content = content;
        ModalLayer.Visibility = Visibility.Visible;
        ModalLayer.Opacity = 0;
        ModalShift.Y = 10;
        ModalScale.ScaleX = 0.96;
        ModalScale.ScaleY = 0.96;
        Animate(ModalLayer, OpacityProperty, 1, 160);
        Animate(ModalShift, TranslateTransform.YProperty, 0, 200);
        Animate(ModalScale, ScaleTransform.ScaleXProperty, 1, 200);
        Animate(ModalScale, ScaleTransform.ScaleYProperty, 1, 200);
    }

    public void CloseModal()
    {
        ModalLayer.Visibility = Visibility.Collapsed;
        ModalHost.Content = null;
    }

    private void Shell_PreviewKeyDown(object sender, WpfKeyEventArgs e)
    {
        if (e.Key == Key.Escape && ModalLayer.Visibility == Visibility.Visible)
        {
            CloseModal();
            e.Handled = true;
        }
    }

    private void ModalBackdrop_MouseDown(object sender, MouseButtonEventArgs e)
    {
        CloseModal();
    }

    private void ModalCard_MouseDown(object sender, MouseButtonEventArgs e)
    {
        e.Handled = true;
    }

    private static void Animate(IAnimatable target, DependencyProperty property, double to, int ms)
    {
        target.BeginAnimation(property,
            new DoubleAnimation(to, TimeSpan.FromMilliseconds(ms)) { EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut } });
    }

    /// <summary>Throughput of the last minute, recorded from start whatever page is open.</summary>
    internal TrafficHistory Traffic { get; }

    /// <summary>Kept alive from the start so the chart is ready when opened.</summary>
    internal MonitorPage Monitor { get; }

    public void Navigate(string page)
    {
        var target = page switch
        {
            "nodes" => NavNodes,
            "modes" => NavModes,
            "rules" => NavRules,
            "monitor" => NavMonitor,
            "logs" => NavLogs,
            "settings" => NavSettings,
            _ => NavOverview
        };
        target.IsChecked = true;
    }

    internal T? PageOf<T>() where T : class, IPage => _pages.Values.OfType<T>().FirstOrDefault();

    private void Nav_Checked(object sender, RoutedEventArgs e)
    {
        if (sender is not WpfRadioButton item || !_factories.TryGetValue(item, out var factory))
            return;

        if (!_pages.TryGetValue(item, out var page))
            _pages[item] = page = factory();

        _current?.OnHidden();
        _current = page;
        PageTitle.Text = page.Title;
        PageSubtitle.Text = page.Subtitle;
        PageActions.Content = page.Actions;
        PageHost.Content = page;
        page.Refresh();
        page.OnShown();

        PageHost.Opacity = 0;
        PageShift.Y = 8;
        PageHost.BeginAnimation(OpacityProperty, new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(160)));
        PageShift.BeginAnimation(TranslateTransform.YProperty,
            new DoubleAnimation(8, 0, TimeSpan.FromMilliseconds(210)) { EasingFunction = new CubicEase { EasingMode = EasingMode.EaseOut } });
    }

    private void TitleBar_MouseLeftButtonDown(object sender, MouseButtonEventArgs e)
    {
        if (e.ClickCount == 2)
        {
            _bridge.ToggleMaximizeWindow();
            UpdateWindowButtons();
            return;
        }

        _bridge.BeginWindowDrag();
    }

    private void WinMin_Click(object sender, RoutedEventArgs e)
    {
        _bridge.MinimizeWindow();
    }

    private void WinMax_Click(object sender, RoutedEventArgs e)
    {
        _bridge.ToggleMaximizeWindow();
        UpdateWindowButtons();
    }

    private void WinClose_Click(object sender, RoutedEventArgs e)
    {
        _bridge.CloseWindow();
    }

    private void UpdateWindowButtons()
    {
        var max = _bridge.IsWindowMaximized;
        WinMaxButton.Tag = max ? UiKit.GlyphRestore : UiKit.GlyphMaximize;
        WinMaxButton.ToolTip = TrExtension.Tr(max ? "Restore" : "Maximize");
    }

    private void TopStatusPill_Click(object sender, MouseButtonEventArgs e)
    {
        Navigate(_current is OverviewPage ? "nodes" : "overview");
    }

    private void TopPing_Click(object sender, RoutedEventArgs e)
    {
        if (_bridge.CurrentServer is { } current)
        {
            _bridge.TestServersAsync(new[] { current }).Forget();
            ShowToast(TrExtension.Tr("Testing"));
        }
        else
        {
            _bridge.TestServersAsync(null).Forget();
            ShowToast(TrExtension.Tr("Testing"));
        }
    }

    private void Toggle_Click(object sender, RoutedEventArgs e)
    {
        _bridge.ToggleConnection();
    }

    private void Theme_Click(object sender, RoutedEventArgs e)
    {
        ThemeManager.Toggle();
        ShowToast(ThemeManager.IsDark ? TrExtension.Tr("Switched to Dark theme") : TrExtension.Tr("Switched to Light theme"));
    }

    private void RefreshChrome()
    {
        var state = _bridge.State;
        var started = state == State.Started;
        var (text, brushKey) = state switch
        {
            State.Started => (TrExtension.Tr("Connected"), "Success"),
            State.Starting => (TrExtension.Tr("Connecting"), "Accent"),
            State.Stopping => (TrExtension.Tr("Disconnecting"), "Accent"),
            _ => (TrExtension.Tr("Not connected"), "Text3")
        };

        NavState.Text = text;
        NavState.Foreground = UiKit.Brush(started ? "Success" : "Text1");
        NavDot.Fill = UiKit.Brush(brushKey);
        NavDotHalo.Visibility = started ? Visibility.Visible : Visibility.Collapsed;
        UpdateNavPulse(started);
        NavPod.BorderBrush = UiKit.Brush(started ? "SuccessBorder" : "CardStroke");

        var server = _bridge.CurrentServer;
        NavServer.Text = server?.Remarks is { Length: > 0 } r ? r : TrExtension.Tr("No node selected");
        NavMode.Text = _bridge.CurrentMode?.i18NRemark is { Length: > 0 } m ? m : TrExtension.Tr("No mode selected");

        TopStatusDot.Fill = UiKit.Brush(brushKey);
        TopNodeText.Text = server?.Remarks is { Length: > 0 } sr ? sr : TrExtension.Tr("No node selected");
        TopPingText.Text = server != null ? UiKit.DelayText(server.Delay) : string.Empty;
        TopPingText.Foreground = server != null ? UiKit.DelayBrush(server.Delay) : UiKit.Brush("Text3");
        TopStatusPill.BorderBrush = UiKit.Brush(started ? "SuccessBorder" : "Stroke");

        NavToggle.IsEnabled = !_bridge.IsBusy;
        NavToggle.ToolTip = started ? TrExtension.Tr("Disconnect") : TrExtension.Tr("Connect");
        NavToggle.Background = UiKit.Brush(started ? "SuccessSoft" : "Layer2");
        NavToggle.BorderBrush = UiKit.Brush(started ? "SuccessBorder" : "StrokeStrong");
        NavToggle.Foreground = UiKit.Brush(started ? "Success" : "Text1");

        PortMixed.Text = $"SOCKS {Global.Settings.Socks5LocalPort}";
        PortHttp.Text = $"HTTP {Global.Settings.HTTPLocalPort}";
        if (!started)
            NavSpeed.Text = string.Empty;

        NavNodes.Uid = _bridge.Servers.Count > 0 ? _bridge.Servers.Count.ToString() : string.Empty;
        NavModes.Uid = _bridge.Modes.Count > 0 ? _bridge.Modes.Count.ToString() : string.Empty;

        ThemeButton.Tag = ThemeManager.IsDark ? UiKit.GlyphSun : UiKit.GlyphMoon;
        ThemeButton.ToolTip = ThemeManager.IsDark ? TrExtension.Tr("Switch to Light theme") : TrExtension.Tr("Switch to Dark theme");
    }

    private void UpdateNavPulse(bool active)
    {
        if (active && _navPulse == null)
        {
            var scaleX = new DoubleAnimation(0.9, 1.55, TimeSpan.FromSeconds(1.4))
            {
                RepeatBehavior = RepeatBehavior.Forever,
                EasingFunction = new SineEase { EasingMode = EasingMode.EaseOut }
            };
            var scaleY = new DoubleAnimation(0.9, 1.55, TimeSpan.FromSeconds(1.4))
            {
                RepeatBehavior = RepeatBehavior.Forever,
                EasingFunction = new SineEase { EasingMode = EasingMode.EaseOut }
            };
            var fade = new DoubleAnimation(0.45, 0.0, TimeSpan.FromSeconds(1.4))
            {
                RepeatBehavior = RepeatBehavior.Forever,
                EasingFunction = new SineEase { EasingMode = EasingMode.EaseOut }
            };
            Storyboard.SetTarget(scaleX, NavDotHaloScale);
            Storyboard.SetTargetProperty(scaleX, new PropertyPath(ScaleTransform.ScaleXProperty));
            Storyboard.SetTarget(scaleY, NavDotHaloScale);
            Storyboard.SetTargetProperty(scaleY, new PropertyPath(ScaleTransform.ScaleYProperty));
            Storyboard.SetTarget(fade, NavDotHalo);
            Storyboard.SetTargetProperty(fade, new PropertyPath(OpacityProperty));
            _navPulse = new Storyboard { Children = { scaleX, scaleY, fade } };
            _navPulse.Begin();
        }
        else if (!active && _navPulse != null)
        {
            _navPulse.Stop();
            _navPulse = null;
        }
    }

    #region Modern Native Subscription Manager Modal

    public void OpenSubscriptionsModal()
    {
        var root = new DockPanel { MinWidth = 640 };

        // Header
        var header = new Grid { Margin = new Thickness(0, 0, 0, 16) };
        header.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        header.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var titleStack = new StackPanel();
        titleStack.Children.Add(new TextBlock { Text = TrExtension.Tr("Manage Subscriptions"), Style = (Style)FindResource("DetailTitle") });
        titleStack.Children.Add(new TextBlock
        {
            Text = TrExtension.Tr("Add, edit, toggle or sync remote node subscriptions"),
            Style = (Style)FindResource("Caption"),
            Margin = new Thickness(0, 2, 0, 0)
        });
        header.Children.Add(titleStack);

        var actionsRight = new StackPanel { Orientation = WpfOrientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
        var syncDirect = new WpfButton
        {
            Style = (Style)FindResource("SubtleButton"),
            Content = TrExtension.Tr("Update Servers (No Proxy)"),
            Tag = UiKit.GlyphSync,
            Margin = new Thickness(0, 0, 8, 0)
        };
        syncDirect.Click += (_, _) =>
        {
            CloseModal();
            _bridge.UpdateSubscriptions(false);
        };
        var syncProxy = new WpfButton
        {
            Style = (Style)FindResource("SubtleButton"),
            Content = TrExtension.Tr("Update Servers (Use Proxy)"),
            Tag = UiKit.GlyphShield,
            Margin = new Thickness(0, 0, 8, 0)
        };
        syncProxy.Click += (_, _) =>
        {
            CloseModal();
            _bridge.UpdateSubscriptions(true);
        };
        var closeBtn = new WpfButton { Style = (Style)FindResource("IconButton"), Tag = UiKit.GlyphClose, ToolTip = TrExtension.Tr("Close") };
        closeBtn.Click += (_, _) => CloseModal();

        actionsRight.Children.Add(syncDirect);
        actionsRight.Children.Add(syncProxy);
        actionsRight.Children.Add(closeBtn);
        Grid.SetColumn(actionsRight, 1);
        header.Children.Add(actionsRight);
        DockPanel.SetDock(header, Dock.Top);
        root.Children.Add(header);

        // Editor Form (Bottom)
        var editingIndex = -1;
        var formBorder = new Border
        {
            Background = UiKit.Brush("Layer2"),
            BorderBrush = UiKit.Brush("Stroke"),
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(12),
            Padding = new Thickness(16, 14, 16, 14),
            Margin = new Thickness(0, 14, 0, 0)
        };

        var formStack = new StackPanel();
        var formHeader = new TextBlock { Text = TrExtension.Tr("Add Subscription"), Style = (Style)FindResource("SectionTitle"), FontSize = 13.5, Margin = new Thickness(0, 0, 0, 10) };
        formStack.Children.Add(formHeader);

        var row1 = new Grid { Margin = new Thickness(0, 0, 0, 8) };
        row1.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1.2, GridUnitType.Star) });
        row1.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(10) });
        row1.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(2.5, GridUnitType.Star) });

        var remarkBox = new WpfTextBox { Style = (Style)FindResource("Field"), Tag = TrExtension.Tr("Remark (Group Name)") };
        var linkBox = new WpfTextBox { Style = (Style)FindResource("Field"), Tag = "https://example.com/sub?token=..." };
        Grid.SetColumn(linkBox, 2);
        row1.Children.Add(remarkBox);
        row1.Children.Add(linkBox);
        formStack.Children.Add(row1);

        var row2 = new Grid();
        row2.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1.4, GridUnitType.Star) });
        row2.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(10) });
        row2.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        row2.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(10) });
        row2.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        row2.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var uaBox = new WpfTextBox { Style = (Style)FindResource("Field"), Text = WebUtil.DefaultUserAgent, Tag = "User-Agent" };
        var intervalBox = new WpfTextBox
        {
            Style = (Style)FindResource("Field"),
            Text = "0",
            Tag = TrExtension.Tr("Hours, 0 = use provider, -1 = disable"),
            ToolTip = TrExtension.Tr("Hours, 0 = use provider, -1 = disable")
        };
        Grid.SetColumn(intervalBox, 2);

        var cancelEditBtn = new WpfButton
        {
            Style = (Style)FindResource("GhostButton"),
            Content = TrExtension.Tr("Unselect"),
            Visibility = Visibility.Collapsed,
            Margin = new Thickness(0, 0, 8, 0)
        };
        Grid.SetColumn(cancelEditBtn, 4);

        var saveSubBtn = new WpfButton
        {
            Style = (Style)FindResource("AccentButton"),
            Content = TrExtension.Tr("Add"),
            Tag = UiKit.GlyphAdd
        };
        Grid.SetColumn(saveSubBtn, 5);

        row2.Children.Add(uaBox);
        row2.Children.Add(intervalBox);
        row2.Children.Add(cancelEditBtn);
        row2.Children.Add(saveSubBtn);
        formStack.Children.Add(row2);
        formBorder.Child = formStack;
        DockPanel.SetDock(formBorder, Dock.Bottom);
        root.Children.Add(formBorder);

        // Subscription Cards List
        var listStack = new StackPanel();
        var scroll = new ScrollViewer
        {
            Style = (Style)FindResource("PageScroll"),
            MaxHeight = 320,
            Content = listStack
        };
        root.Children.Add(scroll);

        void ResetEditor()
        {
            editingIndex = -1;
            formHeader.Text = TrExtension.Tr("Add Subscription");
            remarkBox.Text = string.Empty;
            linkBox.Text = string.Empty;
            uaBox.Text = WebUtil.DefaultUserAgent;
            intervalBox.Text = "0";
            saveSubBtn.Content = TrExtension.Tr("Add");
            saveSubBtn.Tag = UiKit.GlyphAdd;
            cancelEditBtn.Visibility = Visibility.Collapsed;
        }

        void RebuildList()
        {
            listStack.Children.Clear();
            if (Global.Settings.Subscription.Count == 0)
            {
                listStack.Children.Add(new StackPanel
                {
                    Margin = new Thickness(0, 36, 0, 36),
                    HorizontalAlignment = WpfHorizontalAlignment.Center,
                    Children =
                    {
                        new TextBlock { Text = UiKit.GlyphSync, Style = (Style)FindResource("EmptyGlyph") },
                        new TextBlock { Text = TrExtension.Tr("No subscription link"), Style = (Style)FindResource("SectionTitle"), HorizontalAlignment = WpfHorizontalAlignment.Center, Margin = new Thickness(0, 10, 0, 4) },
                        new TextBlock { Text = TrExtension.Tr("Add a subscription URL below to automatically import nodes."), Style = (Style)FindResource("Caption"), HorizontalAlignment = WpfHorizontalAlignment.Center }
                    }
                });
                return;
            }

            for (var i = 0; i < Global.Settings.Subscription.Count; i++)
            {
                var idx = i;
                var sub = Global.Settings.Subscription[i];
                var nodeCount = Global.Settings.Server.Count(s => s.Group == sub.Remark);

                var cardGrid = new Grid();
                cardGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
                cardGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
                cardGrid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

                var toggle = new WpfCheckBox
                {
                    Style = (Style)FindResource("Switch"),
                    IsChecked = sub.Enable,
                    VerticalAlignment = VerticalAlignment.Center,
                    Margin = new Thickness(0, 0, 14, 0)
                };
                toggle.Click += (_, _) =>
                {
                    sub.Enable = toggle.IsChecked == true;
                    Configuration.SaveAsync().Forget();
                };
                cardGrid.Children.Add(toggle);

                var infoStack = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
                var titleRow = new WrapPanel { VerticalAlignment = VerticalAlignment.Center };
                var displayName = string.IsNullOrWhiteSpace(sub.Title) || sub.Title == sub.Remark ? sub.Remark : $"{sub.Remark} ({sub.Title})";
                titleRow.Children.Add(new TextBlock { Text = displayName, Style = (Style)FindResource("Body"), FontWeight = FontWeights.SemiBold, Margin = new Thickness(0, 0, 8, 0) });
                titleRow.Children.Add(new Border
                {
                    Style = (Style)FindResource("TagOn"),
                    Padding = new Thickness(6, 1, 6, 1),
                    Child = new TextBlock { Text = $"{nodeCount} nodes", Style = (Style)FindResource("Mono"), FontSize = 10.5, Foreground = UiKit.Brush("Accent") }
                });
                if (sub.Expire is { } exp)
                {
                    var expDate = DateTimeOffset.FromUnixTimeSeconds(exp).LocalDateTime;
                    var daysLeft = (expDate - DateTime.Now).TotalDays;
                    titleRow.Children.Add(new Border
                    {
                        Style = (Style)FindResource("TagValue"),
                        Padding = new Thickness(6, 1, 6, 1),
                        Child = new TextBlock
                        {
                            Text = $"{TrExtension.Tr("Expire")}: {expDate:yyyy-MM-dd}",
                            Style = (Style)FindResource("Mono"),
                            FontSize = 10.5,
                            Foreground = UiKit.Brush(daysLeft < 7 ? "Warning" : "Text2")
                        }
                    });
                }
                infoStack.Children.Add(titleRow);

                infoStack.Children.Add(new TextBlock
                {
                    Text = sub.Link,
                    Style = (Style)FindResource("Mono"),
                    FontSize = 11,
                    Foreground = UiKit.Brush("Text3"),
                    Margin = new Thickness(0, 3, 12, 0)
                });

                if (sub.Upload is { } up && sub.Download is { } down)
                {
                    var used = up + down;
                    var usageText = sub.Total is { } tot
                        ? $"{SubscriptionParser.FormatBytes(used)} / {SubscriptionParser.FormatBytes(tot)}"
                        : $"{SubscriptionParser.FormatBytes(used)} / ∞";

                    var usageRow = new Grid { Margin = new Thickness(0, 6, 16, 0) };
                    usageRow.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(180) });
                    usageRow.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

                    var ratio = sub.Total is > 0 ? Math.Clamp((double)used / sub.Total.Value, 0, 1) : 0.15;
                    var barTrack = new Border
                    {
                        Height = 6,
                        CornerRadius = new CornerRadius(3),
                        Background = UiKit.Brush("Layer3"),
                        VerticalAlignment = VerticalAlignment.Center,
                        Child = new Border
                        {
                            Height = 6,
                            Width = 180 * ratio,
                            CornerRadius = new CornerRadius(3),
                            HorizontalAlignment = WpfHorizontalAlignment.Left,
                            Background = UiKit.Brush(ratio > 0.85 ? "Danger" : ratio > 0.65 ? "Warning" : "AccentGradient")
                        }
                    };
                    usageRow.Children.Add(barTrack);

                    var usageLabel = new TextBlock
                    {
                        Text = usageText,
                        Style = (Style)FindResource("Mono"),
                        FontSize = 11,
                        Margin = new Thickness(10, 0, 0, 0),
                        VerticalAlignment = VerticalAlignment.Center
                    };
                    Grid.SetColumn(usageLabel, 1);
                    usageRow.Children.Add(usageLabel);
                    infoStack.Children.Add(usageRow);
                }

                Grid.SetColumn(infoStack, 1);
                cardGrid.Children.Add(infoStack);

                var btnRow = new StackPanel { Orientation = WpfOrientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
                var editBtn = new WpfButton { Style = (Style)FindResource("IconButton"), Tag = UiKit.GlyphEdit, ToolTip = TrExtension.Tr("Edit") };
                editBtn.Click += (_, _) =>
                {
                    editingIndex = idx;
                    formHeader.Text = $"{TrExtension.Tr("Modify")}: {sub.Remark}";
                    remarkBox.Text = sub.Remark;
                    linkBox.Text = sub.Link;
                    uaBox.Text = string.IsNullOrWhiteSpace(sub.UserAgent) ? WebUtil.DefaultUserAgent : sub.UserAgent;
                    intervalBox.Text = sub.UpdateInterval.ToString();
                    saveSubBtn.Content = TrExtension.Tr("Save");
                    saveSubBtn.Tag = UiKit.GlyphSave;
                    cancelEditBtn.Visibility = Visibility.Visible;
                };

                var copyBtn = new WpfButton { Style = (Style)FindResource("IconButton"), Tag = UiKit.GlyphCopy, ToolTip = TrExtension.Tr("Copy link") };
                copyBtn.Click += (_, _) =>
                {
                    try
                    {
                        WpfClipboard.SetText(sub.Link);
                        ShowToast(TrExtension.Tr("Share link copied"));
                    }
                    catch
                    {
                        // ignore clipboard errors
                    }
                };

                var delBtn = new WpfButton { Style = (Style)FindResource("IconButton"), Tag = UiKit.GlyphDelete, Foreground = UiKit.Brush("Danger"), ToolTip = TrExtension.Tr("Delete") };
                delBtn.Click += (_, _) =>
                {
                    Global.Settings.Server.RemoveAll(s => s.Group == sub.Remark);
                    Global.Settings.Subscription.RemoveAt(idx);
                    _bridge.ReloadServers();
                    Configuration.SaveAsync().Forget();
                    ResetEditor();
                    RebuildList();
                    ShowToast(TrExtension.Tr("Subscription deleted"));
                };

                btnRow.Children.Add(editBtn);
                btnRow.Children.Add(copyBtn);
                btnRow.Children.Add(delBtn);
                Grid.SetColumn(btnRow, 2);
                cardGrid.Children.Add(btnRow);

                listStack.Children.Add(new Border
                {
                    Background = UiKit.Brush("Layer2"),
                    BorderBrush = UiKit.Brush("Stroke"),
                    BorderThickness = new Thickness(1),
                    CornerRadius = new CornerRadius(10),
                    Padding = new Thickness(14, 10, 12, 10),
                    Margin = new Thickness(0, 0, 0, 8),
                    Child = cardGrid
                });
            }
        }

        cancelEditBtn.Click += (_, _) => ResetEditor();

        saveSubBtn.Click += (_, _) =>
        {
            var remark = remarkBox.Text.Trim();
            var link = linkBox.Text.Trim();
            if (string.IsNullOrWhiteSpace(remark))
            {
                ShowToast(TrExtension.Tr("Remark can not be empty"), true);
                return;
            }
            if (string.IsNullOrWhiteSpace(link) ||
                (!link.StartsWith("http://", StringComparison.OrdinalIgnoreCase) && !link.StartsWith("https://", StringComparison.OrdinalIgnoreCase)))
            {
                ShowToast(TrExtension.Tr("Link must start with http:// or https://"), true);
                return;
            }
            if (!int.TryParse(intervalBox.Text.Trim(), out var interval) || interval < -1)
            {
                ShowToast(TrExtension.Tr("Update interval must be a whole number of hours, 0 or -1"), true);
                return;
            }

            if (editingIndex == -1)
            {
                if (Global.Settings.Subscription.Any(s => s.Remark.Equals(remark, StringComparison.OrdinalIgnoreCase)))
                {
                    ShowToast(TrExtension.Tr("Subscription with the specified remark already exists"), true);
                    return;
                }

                Global.Settings.Subscription.Add(new Subscription
                {
                    Enable = true,
                    Remark = remark,
                    Link = link,
                    UserAgent = uaBox.Text.Trim(),
                    UpdateInterval = interval
                });
                ShowToast(TrExtension.Tr("Saved"));
            }
            else if (editingIndex >= 0 && editingIndex < Global.Settings.Subscription.Count)
            {
                var item = Global.Settings.Subscription[editingIndex];
                foreach (var srv in Global.Settings.Server.Where(s => s.Group == item.Remark))
                    srv.Group = remark;

                item.Remark = remark;
                item.Link = link;
                item.UserAgent = uaBox.Text.Trim();
                item.UpdateInterval = interval;
                _bridge.ReloadServers();
                ShowToast(TrExtension.Tr("Saved"));
            }

            Configuration.SaveAsync().Forget();
            ResetEditor();
            RebuildList();
            _current?.Refresh();
        };

        RebuildList();
        ShowModal(root);
    }

    #endregion
}
