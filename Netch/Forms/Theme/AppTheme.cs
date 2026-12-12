using System.Drawing.Drawing2D;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using Microsoft.Win32;

namespace Netch.Forms.Theme;

/// <summary>
///     Material 3 tonal colours generated from Hiddify's seed <c>#293CA0</c>, plus Hiddify's connect-button
///     state colours. One instance for light, one for dark.
/// </summary>
public sealed record Palette(
    Color Primary,
    Color OnPrimary,
    Color PrimaryContainer,
    Color OnPrimaryContainer,
    Color Surface,
    Color SurfaceContainer,
    Color SurfaceContainerHigh,
    Color Field,
    Color OnSurface,
    Color OnSurfaceVariant,
    Color Outline,
    Color OutlineVariant,
    Color Error,
    Color Idle,
    Color Connected,
    Color Busy,
    Color Degraded,
    Color Danger,
    Color OnStatus);

/// <summary>
///     The single place for Netch's colours, type and spacing, and the one call (<see cref="Attach" />) that
///     styles a window. Light or dark follows the Windows app theme and switches live.
/// </summary>
public static class AppTheme
{
    // Same values as Ui/Palette.Light.xaml and Ui/Palette.Dark.xaml, so classic dialogs match the new interface.
    public static readonly Palette Light = new(
        Primary: Color.FromArgb(0x4F, 0x46, 0xE5),
        OnPrimary: Color.White,
        PrimaryContainer: Color.FromArgb(0xEE, 0xF2, 0xFF),
        OnPrimaryContainer: Color.FromArgb(0x31, 0x2E, 0x81),
        Surface: Color.FromArgb(0xF4, 0xF6, 0xFB),
        SurfaceContainer: Color.FromArgb(0xFF, 0xFF, 0xFF),
        SurfaceContainerHigh: Color.FromArgb(0xEE, 0xF2, 0xF8),
        Field: Color.FromArgb(0xF8, 0xFA, 0xFC),
        OnSurface: Color.FromArgb(0x0F, 0x17, 0x2A),
        OnSurfaceVariant: Color.FromArgb(0x47, 0x55, 0x69),
        Outline: Color.FromArgb(0xCB, 0xD5, 0xE1),
        OutlineVariant: Color.FromArgb(0xE2, 0xE8, 0xF0),
        Error: Color.FromArgb(0xE1, 0x1D, 0x48),
        Idle: Color.FromArgb(0x4F, 0x46, 0xE5),
        Connected: Color.FromArgb(0x05, 0x96, 0x69),
        Busy: Color.FromArgb(0x25, 0x63, 0xEB),
        Degraded: Color.FromArgb(0xD9, 0x77, 0x06),
        Danger: Color.FromArgb(0xE1, 0x1D, 0x48),
        OnStatus: Color.White);

    public static readonly Palette Dark = new(
        Primary: Color.FromArgb(0x63, 0x66, 0xF1),
        OnPrimary: Color.White,
        PrimaryContainer: Color.FromArgb(0x1E, 0x1B, 0x4B),
        OnPrimaryContainer: Color.FromArgb(0xE0, 0xE7, 0xFF),
        Surface: Color.FromArgb(0x09, 0x0D, 0x16),
        SurfaceContainer: Color.FromArgb(0x11, 0x18, 0x27),
        SurfaceContainerHigh: Color.FromArgb(0x1A, 0x23, 0x36),
        Field: Color.FromArgb(0x14, 0x1D, 0x2F),
        OnSurface: Color.FromArgb(0xF8, 0xFA, 0xFC),
        OnSurfaceVariant: Color.FromArgb(0x94, 0xA3, 0xB8),
        Outline: Color.FromArgb(0x2E, 0x3C, 0x56),
        OutlineVariant: Color.FromArgb(0x1E, 0x29, 0x3B),
        Error: Color.FromArgb(0xF4, 0x3F, 0x5E),
        Idle: Color.FromArgb(0x63, 0x66, 0xF1),
        Connected: Color.FromArgb(0x10, 0xB9, 0x81),
        Busy: Color.FromArgb(0x38, 0xBD, 0xF8),
        Degraded: Color.FromArgb(0xF5, 0x9E, 0x0B),
        Danger: Color.FromArgb(0xF4, 0x3F, 0x5E),
        OnStatus: Color.White);

    #region Type and spacing

    public const string FontFamily = "Microsoft YaHei UI";

    /// <summary>Body text, labels, fields: the 9pt the windows already used.</summary>
    public static readonly Font Body = new(FontFamily, 9F, FontStyle.Regular, GraphicsUnit.Point);

    /// <summary>Card and section titles.</summary>
    public static readonly Font Title = new(FontFamily, 9F, FontStyle.Bold, GraphicsUnit.Point);

    /// <summary>Window headline (main window app name).</summary>
    public static readonly Font Headline = new(FontFamily, 13F, FontStyle.Bold, GraphicsUnit.Point);

    /// <summary>Status line and hints.</summary>
    public static readonly Font Caption = new(FontFamily, 8.5F, FontStyle.Regular, GraphicsUnit.Point);

    /// <summary>Spacing steps on a base of 4.</summary>
    public const int Space1 = 4, Space2 = 8, Space3 = 12, Space4 = 16, Space6 = 24;

    public const int CardRadius = 10;

    public const int ButtonHeight = 32;

    #endregion

    private static readonly ConditionalWeakTable<Control, object> Hooked = new();

    private static readonly ConditionalWeakTable<Button, ButtonVisual> ButtonVisuals = new();

    private static readonly HashSet<Button> PrimaryButtons = new();

    private static bool? _darkOverride;

    static AppTheme()
    {
        IsDark = ReadSystemDark();
        ToolStripManager.Renderer = new ThemeRenderer();

        SystemEvents.UserPreferenceChanged += (_, e) =>
        {
            if (e.Category is not (UserPreferenceCategory.General or UserPreferenceCategory.Color or UserPreferenceCategory.VisualStyle))
                return;

            if (_darkOverride != null)
                return;

            var dark = ReadSystemDark();
            if (dark == IsDark)
                return;

            ApplyDarkState(dark);
        };
    }

    public static bool IsDark { get; private set; }

    public static bool? DarkOverride => _darkOverride;

    public static void SetDarkOverride(bool? darkOverride)
    {
        _darkOverride = darkOverride;
        var next = darkOverride ?? ReadSystemDark();
        if (next != IsDark)
            ApplyDarkState(next);
    }

    private static void ApplyDarkState(bool dark)
    {
        IsDark = dark;
        ToolStripManager.Renderer = new ThemeRenderer();
        foreach (var form in Application.OpenForms.Cast<Form>().ToArray())
            ApplyTree(form);

        ModeChanged?.Invoke(null, EventArgs.Empty);
    }

    public static Palette Colors => IsDark ? Dark : Light;

    /// <summary>Raised once when Windows switches between light and dark, after the classic windows were repainted.</summary>
    public static event EventHandler? ModeChanged;

    /// <summary>Raised after the light/dark switch has been applied to every open window.</summary>
    public static event EventHandler? Changed;

    /// <summary>
    ///     Themes the form now and every control added to it later, sets the title bar to match, and keeps
    ///     following the Windows light/dark setting. Call once, after <c>InitializeComponent</c>.
    /// </summary>
    public static void Attach(Form form)
    {
        if (form.IsHandleCreated)
            ApplyTitleBar(form);

        form.HandleCreated += (_, _) => ApplyTitleBar(form);
        // Again on Load: windows that build controls in code after InitializeComponent (ServerForm)
        // or set properties late are themed with their final contents.
        form.Load += (_, _) => ApplyTree(form);
        ApplyTree(form);
    }

    /// <summary>Marks a button as the window's main action: filled with the primary colour.</summary>
    public static void SetPrimary(Button button)
    {
        PrimaryButtons.Add(button);
        button.Disposed += (_, _) => PrimaryButtons.Remove(button);
        button.Invalidate();
    }

    private static bool ReadSystemDark()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");
            return key?.GetValue("AppsUseLightTheme") is 0;
        }
        catch
        {
            return false;
        }
    }

    private static void ApplyTree(Control root)
    {
        Apply(root);
        foreach (Control child in root.Controls)
            ApplyTree(child);

        if (root is Form form)
        {
            if (form.IsHandleCreated)
                ApplyTitleBar(form);

            form.Invalidate(true);
            Changed?.Invoke(form, EventArgs.Empty);
        }
    }

    private static void Apply(Control control)
    {
        var c = Colors;
        var first = !Hooked.TryGetValue(control, out _);
        if (first)
        {
            Hooked.Add(control, new object());
            control.ControlAdded += (_, e) =>
            {
                if (e.Control != null)
                    ApplyTree(e.Control);
            };
        }

        switch (control)
        {
            case Form form:
                form.BackColor = c.Surface;
                form.ForeColor = c.OnSurface;
                if (form.Font.Name is "微软雅黑" or "Microsoft YaHei" or FontFamily)
                    form.Font = Body;
                break;

            case ConnectButton:
                // paints itself from the palette
                break;

            case Button button:
                StyleButton(button, first);
                break;

            case GroupBox groupBox:
                groupBox.BackColor = c.SurfaceContainer;
                groupBox.ForeColor = c.OnSurface;
                if (first)
                    groupBox.Paint += PaintCard;
                break;

            case TabControl tab:
                if (first)
                {
                    SetUserPaint(tab);
                    tab.Paint += PaintTabs;
                    tab.SelectedIndexChanged += (_, _) => tab.Invalidate();
                }

                break;

            case TabPage page:
                page.UseVisualStyleBackColor = false;
                page.BackColor = c.Surface;
                page.ForeColor = c.OnSurface;
                break;

            case ListView list:
                list.BackColor = c.Field;
                list.ForeColor = c.OnSurface;
                list.BorderStyle = BorderStyle.FixedSingle;
                if (first)
                {
                    list.OwnerDraw = true;
                    list.DrawColumnHeader += DrawListHeader;
                    list.DrawItem += (_, e) => e.DrawDefault = true;
                    list.DrawSubItem += (_, e) => e.DrawDefault = true;
                    list.HandleCreated += (_, _) => SetExplorerTheme(list);
                }

                SetExplorerTheme(list);
                break;

            case RichTextBox rich:
                rich.BackColor = c.Field;
                rich.ForeColor = c.OnSurface;
                if (rich.BorderStyle == BorderStyle.Fixed3D)
                    rich.BorderStyle = BorderStyle.FixedSingle;
                break;

            case TextBoxBase textBox:
                textBox.BackColor = c.Field;
                textBox.ForeColor = c.OnSurface;
                if (textBox.BorderStyle == BorderStyle.Fixed3D)
                    textBox.BorderStyle = BorderStyle.FixedSingle;
                break;

            case ComboBox combo:
                combo.BackColor = c.Field;
                combo.ForeColor = c.OnSurface;
                // Native combo with the system's dark "CFD" theme in dark mode: a flat combo draws a
                // bright system border that no property can change.
                combo.FlatStyle = FlatStyle.Standard;
                if (first)
                    combo.HandleCreated += (_, _) => SetComboTheme(combo);

                SetComboTheme(combo);
                break;

            case CheckBox or RadioButton:
                var box = (ButtonBase)control;
                box.ForeColor = c.OnSurface;
                box.BackColor = Color.Transparent;
                if (first)
                {
                    box.Paint += PaintCheck;
                    box.EnabledChanged += (_, _) => box.Invalidate();
                }

                break;

            case LinkLabel link:
                link.LinkColor = link.ActiveLinkColor = c.Primary;
                link.VisitedLinkColor = c.Primary;
                link.BackColor = Color.Transparent;
                break;

            case Label label:
                // Leave deliberately coloured status labels (e.g. red warnings) alone.
                if (!IsCustomColor(label.ForeColor))
                    label.ForeColor = c.OnSurface;
                label.BackColor = Color.Transparent;
                break;

            case ToolStrip strip:
                strip.BackColor = strip is StatusStrip ? c.SurfaceContainer : c.Surface;
                strip.ForeColor = c.OnSurface;
                strip.RenderMode = ToolStripRenderMode.ManagerRenderMode;
                break;

            case PictureBox picture:
                picture.BackColor = Color.Transparent;
                break;

            case DataGridView grid:
                grid.BackgroundColor = c.Field;
                grid.DefaultCellStyle.BackColor = c.Field;
                grid.DefaultCellStyle.ForeColor = c.OnSurface;
                grid.ColumnHeadersDefaultCellStyle.BackColor = c.SurfaceContainer;
                grid.ColumnHeadersDefaultCellStyle.ForeColor = c.OnSurfaceVariant;
                grid.EnableHeadersVisualStyles = false;
                grid.GridColor = c.OutlineVariant;
                break;

            case Panel or TableLayoutPanel or FlowLayoutPanel or SplitContainer or ContainerControl:
                // Containers take their parent's colour (a card's, or the window's).
                control.BackColor = control.Parent?.BackColor ?? c.Surface;
                control.ForeColor = c.OnSurface;
                break;
        }
    }

    /// <summary>A label colour set on purpose (red "new version", status lights) rather than a system default.</summary>
    private static bool IsCustomColor(Color color)
    {
        return !color.IsSystemColor && color != Light.OnSurface && color != Dark.OnSurface && color != Color.Black && color != Color.Empty &&
               color != Color.FromArgb(255, 0, 0, 0);
    }

    #region Cards

    private static void PaintCard(object? sender, PaintEventArgs e)
    {
        if (sender is not GroupBox box)
            return;

        var c = Colors;
        var g = e.Graphics;
        g.Clear(box.Parent?.BackColor ?? c.Surface);
        g.SmoothingMode = SmoothingMode.AntiAlias;

        using (var path = RoundedRect(new Rectangle(0, 0, box.Width - 1, box.Height - 1), CardRadius))
        using (var brush = new SolidBrush(c.SurfaceContainer))
        {
            g.FillPath(brush, path);
        }

        if (!string.IsNullOrEmpty(box.Text))
            TextRenderer.DrawText(g,
                box.Text,
                Title,
                new Point(Space3 - 2, 2),
                box.Enabled ? c.OnSurfaceVariant : WithAlpha(c.OnSurface, 97, c.SurfaceContainer),
                TextFormatFlags.NoPadding);
    }

    #endregion

    #region Buttons

    private sealed class ButtonVisual
    {
        public bool Hover;
        public bool Pressed;
    }

    private static void StyleButton(Button button, bool first)
    {
        button.FlatStyle = FlatStyle.Flat;
        button.FlatAppearance.BorderSize = 0;
        button.UseVisualStyleBackColor = false;
        button.BackColor = button.Parent?.BackColor ?? Colors.Surface;
        button.Cursor = Cursors.Hand;

        if (!first)
            return;

        var visual = new ButtonVisual();
        ButtonVisuals.Add(button, visual);
        button.MouseEnter += (_, _) =>
        {
            visual.Hover = true;
            button.Invalidate();
        };

        button.MouseLeave += (_, _) =>
        {
            visual.Hover = visual.Pressed = false;
            button.Invalidate();
        };

        button.MouseDown += (_, _) =>
        {
            visual.Pressed = true;
            button.Invalidate();
        };

        button.MouseUp += (_, _) =>
        {
            visual.Pressed = false;
            button.Invalidate();
        };

        button.EnabledChanged += (_, _) => button.Invalidate();
        button.ParentChanged += (_, _) => button.BackColor = button.Parent?.BackColor ?? Colors.Surface;
        button.Paint += PaintButton;
    }

    private static bool IsPrimary(Button button)
    {
        // Every Netch window names its save action "ControlButton" (Settings, Process, Route,
        // Global bypass IPs, server editors): that is the window's primary action.
        return PrimaryButtons.Contains(button) || button.Name == "ControlButton" || button.FindForm()?.AcceptButton == button;
    }

    private static void PaintButton(object? sender, PaintEventArgs e)
    {
        if (sender is not Button button)
            return;

        var c = Colors;
        ButtonVisuals.TryGetValue(button, out var visual);
        var g = e.Graphics;
        var back = button.Parent?.BackColor ?? c.Surface;
        g.Clear(back);
        g.SmoothingMode = SmoothingMode.AntiAlias;

        var rect = new Rectangle(1, 1, button.Width - 3, button.Height - 3);
        var radius = Math.Min(rect.Height / 2, 16);
        var primary = IsPrimary(button);

        Color fill, text, border;
        if (!button.Enabled)
        {
            fill = primary ? WithAlpha(c.OnSurface, 31, back) : back;
            text = WithAlpha(c.OnSurface, 97, back);
            border = WithAlpha(c.OnSurface, 31, back);
        }
        else if (primary)
        {
            fill = c.Primary;
            text = c.OnPrimary;
            border = fill;
        }
        else
        {
            fill = back;
            text = c.Primary;
            border = c.Outline;
        }

        // M3 state layers: 8% on hover, 12% when pressed, in the content colour.
        if (button.Enabled && visual != null && (visual.Hover || visual.Pressed))
            fill = Blend(fill, text, visual.Pressed ? 0.12 : 0.08);

        using (var path = RoundedRect(rect, radius))
        {
            using (var brush = new SolidBrush(fill))
                g.FillPath(brush, path);

            if (!primary || !button.Enabled)
                using (var pen = new Pen(border))
                    g.DrawPath(pen, path);

            if (button.Focused && button.Parent?.ContainsFocus == true && button.FindForm()?.ActiveControl == button)
            {
                using var focus = new Pen(c.Primary, 2);
                using var ring = RoundedRect(Rectangle.Inflate(rect, -1, -1), Math.Max(radius - 1, 1));
                g.DrawPath(focus, ring);
            }
        }

        var textRect = rect;
        if (button.Image != null)
        {
            var img = button.Image;
            var x = rect.X + Space3;
            g.DrawImage(img, x, rect.Y + (rect.Height - img.Height) / 2, img.Width, img.Height);
            textRect = new Rectangle(x + img.Width + Space1, rect.Y, rect.Right - x - img.Width - Space1, rect.Height);
        }

        TextRenderer.DrawText(g,
            button.Text,
            button.Font,
            textRect,
            text,
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.SingleLine);
    }

    #endregion

    #region Check boxes and radio buttons

    /// <summary>
    ///     M3 selection controls: an outlined box (or ring) when off, filled with the primary colour and a
    ///     white tick (or dot) when on. Painted over the native glyph so both themes read the same.
    /// </summary>
    private static void PaintCheck(object? sender, PaintEventArgs e)
    {
        if (sender is not ButtonBase box || GetAppearance(box) == System.Windows.Forms.Appearance.Button)
            return;

        var c = Colors;
        var g = e.Graphics;
        g.Clear(box.Parent?.BackColor ?? c.Surface);
        g.SmoothingMode = SmoothingMode.AntiAlias;

        var isChecked = box switch { CheckBox cb => cb.CheckState != CheckState.Unchecked, RadioButton rb => rb.Checked, _ => false };
        var indeterminate = box is CheckBox { CheckState: CheckState.Indeterminate };
        var accent = box.Enabled ? c.Primary : WithAlpha(c.OnSurface, 97, box.Parent?.BackColor ?? c.Surface);
        var outline = box.Enabled ? c.OnSurfaceVariant : accent;
        // Same footprint as the native glyph (13px + 4px gap), so AutoSize widths still fit the text.
        const int size = 13;
        var glyph = new Rectangle(0, (box.Height - size) / 2, size, size);

        if (box is RadioButton)
        {
            using var ring = new Pen(isChecked ? accent : outline, 1.6f);
            g.DrawEllipse(ring, glyph);
            if (isChecked)
            {
                using var dot = new SolidBrush(accent);
                g.FillEllipse(dot, Rectangle.Inflate(glyph, -3, -3));
            }
        }
        else
        {
            using var path = RoundedRect(glyph, 3);
            if (isChecked)
            {
                using var fill = new SolidBrush(accent);
                g.FillPath(fill, path);
                using var tick = new Pen(c.OnPrimary == Color.White || !IsDark ? Color.White : c.OnPrimary, 2f)
                    { StartCap = LineCap.Round, EndCap = LineCap.Round, LineJoin = LineJoin.Round };
                if (indeterminate)
                    g.DrawLine(tick, glyph.X + 4, glyph.Y + size / 2f, glyph.Right - 4, glyph.Y + size / 2f);
                else
                    g.DrawLines(tick,
                        new[]
                        {
                            new PointF(glyph.X + 3f, glyph.Y + 6.5f), new PointF(glyph.X + 5.5f, glyph.Y + 9f),
                            new PointF(glyph.Right - 3f, glyph.Y + 4f)
                        });
            }
            else
            {
                using var pen = new Pen(outline, 1.6f);
                g.DrawPath(pen, path);
            }
        }

        var text = new Rectangle(glyph.Right + 4, 0, box.Width - glyph.Right - 4 + 8, box.Height);
        TextRenderer.DrawText(g,
            box.Text,
            box.Font,
            text,
            box.Enabled ? c.OnSurface : WithAlpha(c.OnSurface, 97, box.Parent?.BackColor ?? c.Surface),
            TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPadding);
    }

    private static System.Windows.Forms.Appearance GetAppearance(ButtonBase box)
    {
        return box switch { CheckBox cb => cb.Appearance, RadioButton rb => rb.Appearance, _ => System.Windows.Forms.Appearance.Normal };
    }

    #endregion

    #region Tabs and lists

    private static void SetUserPaint(Control control)
    {
        var setStyle = typeof(Control).GetMethod("SetStyle", BindingFlags.Instance | BindingFlags.NonPublic);
        setStyle?.Invoke(control,
            new object[] { ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true });
    }

    private static void PaintTabs(object? sender, PaintEventArgs e)
    {
        if (sender is not TabControl tab)
            return;

        var c = Colors;
        var g = e.Graphics;
        g.Clear(tab.Parent?.BackColor ?? c.Surface);
        if (tab.TabCount == 0)
            return;

        var stripBottom = tab.GetTabRect(0).Bottom;
        using (var divider = new Pen(c.OutlineVariant))
            g.DrawLine(divider, 0, stripBottom, tab.Width, stripBottom);

        for (var i = 0; i < tab.TabCount; i++)
        {
            var r = tab.GetTabRect(i);
            var selected = i == tab.SelectedIndex;
            TextRenderer.DrawText(g,
                tab.TabPages[i].Text,
                selected ? Title : tab.Font,
                r,
                selected ? c.Primary : c.OnSurfaceVariant,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);

            if (selected)
            {
                using var indicator = new SolidBrush(c.Primary);
                g.FillRectangle(indicator, r.X + Space2, stripBottom - 2, r.Width - Space4, 3);
            }
        }
    }

    private static void DrawListHeader(object? sender, DrawListViewColumnHeaderEventArgs e)
    {
        var c = Colors;
        using (var back = new SolidBrush(c.SurfaceContainer))
            e.Graphics.FillRectangle(back, e.Bounds);

        using (var line = new Pen(c.OutlineVariant))
            e.Graphics.DrawLine(line, e.Bounds.Left, e.Bounds.Bottom - 1, e.Bounds.Right, e.Bounds.Bottom - 1);

        var text = new Rectangle(e.Bounds.X + Space2, e.Bounds.Y, e.Bounds.Width - Space2, e.Bounds.Height);
        TextRenderer.DrawText(e.Graphics,
            e.Header?.Text,
            Title,
            text,
            c.OnSurfaceVariant,
            TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.SingleLine);
    }

    #endregion

    #region Helpers

    public static GraphicsPath RoundedRect(Rectangle r, int radius)
    {
        var path = new GraphicsPath();
        var d = Math.Max(1, Math.Min(radius * 2, Math.Min(r.Width, r.Height)));
        path.AddArc(r.X, r.Y, d, d, 180, 90);
        path.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        path.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        path.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        path.CloseFigure();
        return path;
    }

    /// <summary>Mixes <paramref name="over" /> into <paramref name="baseColor" /> by <paramref name="amount" /> (0–1).</summary>
    public static Color Blend(Color baseColor, Color over, double amount)
    {
        return Color.FromArgb((int)(baseColor.R + (over.R - baseColor.R) * amount),
            (int)(baseColor.G + (over.G - baseColor.G) * amount),
            (int)(baseColor.B + (over.B - baseColor.B) * amount));
    }

    /// <summary>An opaque colour equal to <paramref name="color" /> at <paramref name="alpha" />/255 over <paramref name="back" />.</summary>
    public static Color WithAlpha(Color color, int alpha, Color back)
    {
        return Blend(back, color, alpha / 255.0);
    }

    private static void SetExplorerTheme(Control control)
    {
        if (!control.IsHandleCreated)
            return;

        try
        {
            // Dark: dark scroll bars and selection. Light: the classic list (the Explorer style adds
            // column lines across the rows).
            ThemeNativeMethods.SetWindowTheme(control.Handle, IsDark ? "DarkMode_Explorer" : null, null);
        }
        catch
        {
            // cosmetic only
        }
    }

    private static void SetComboTheme(ComboBox combo)
    {
        if (!combo.IsHandleCreated)
            return;

        try
        {
            ThemeNativeMethods.SetWindowTheme(combo.Handle, IsDark ? "DarkMode_CFD" : "Explorer", null);
        }
        catch
        {
            // cosmetic only
        }
    }

    private static void ApplyTitleBar(Form form)
    {
        try
        {
            var dark = IsDark ? 1 : 0;
            ThemeNativeMethods.DwmSetWindowAttribute(form.Handle, ThemeNativeMethods.DWMWA_USE_IMMERSIVE_DARK_MODE, ref dark, sizeof(int));

            // Windows 11: caption the same colour as the window, as in Hiddify's desktop app.
            var surface = Colors.Surface;
            var caption = surface.R | (surface.G << 8) | (surface.B << 16);
            ThemeNativeMethods.DwmSetWindowAttribute(form.Handle, ThemeNativeMethods.DWMWA_CAPTION_COLOR, ref caption, sizeof(int));
        }
        catch
        {
            // cosmetic only; older Windows ignores or lacks these attributes
        }
    }

    #endregion
}

internal static class ThemeNativeMethods
{
    public const int DWMWA_USE_IMMERSIVE_DARK_MODE = 20;
    public const int DWMWA_CAPTION_COLOR = 35;

    [DllImport("dwmapi.dll")]
    public static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);

    [DllImport("uxtheme.dll", CharSet = CharSet.Unicode)]
    public static extern int SetWindowTheme(IntPtr hwnd, string? subAppName, string? subIdList);
}
