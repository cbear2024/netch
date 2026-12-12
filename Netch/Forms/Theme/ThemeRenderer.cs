namespace Netch.Forms.Theme;

/// <summary>Menus, context menus and the status bar in the current palette.</summary>
public sealed class ThemeRenderer : ToolStripProfessionalRenderer
{
    public ThemeRenderer() : base(new ThemeColorTable(AppTheme.Colors))
    {
        RoundedEdges = false;
    }

    protected override void OnRenderItemText(ToolStripItemTextRenderEventArgs e)
    {
        var c = AppTheme.Colors;
        // Keep deliberately coloured items (e.g. the red "new version" label).
        if (e.Item.ForeColor == Color.Red || e.Item.ForeColor == Color.Blue)
            e.TextColor = e.Item.ForeColor == Color.Red ? c.Error : c.Primary;
        else
            e.TextColor = e.Item.Enabled ? c.OnSurface : AppTheme.WithAlpha(c.OnSurface, 97, c.Surface);

        base.OnRenderItemText(e);
    }

    protected override void OnRenderArrow(ToolStripArrowRenderEventArgs e)
    {
        e.ArrowColor = AppTheme.Colors.OnSurfaceVariant;
        base.OnRenderArrow(e);
    }

    protected override void OnRenderToolStripBorder(ToolStripRenderEventArgs e)
    {
        if (e.ToolStrip is ToolStripDropDown)
        {
            using var pen = new Pen(AppTheme.Colors.OutlineVariant);
            e.Graphics.DrawRectangle(pen, 0, 0, e.AffectedBounds.Width - 1, e.AffectedBounds.Height - 1);
        }

        // Menu bar and status bar: no border, as in Hiddify's flat app bar.
    }

    protected override void OnRenderSeparator(ToolStripSeparatorRenderEventArgs e)
    {
        using var pen = new Pen(AppTheme.Colors.OutlineVariant);
        var y = e.Item.Height / 2;
        e.Graphics.DrawLine(pen, AppTheme.Space2, y, e.Item.Width - AppTheme.Space2, y);
    }

    private sealed class ThemeColorTable : ProfessionalColorTable
    {
        private readonly Palette _c;

        public ThemeColorTable(Palette c)
        {
            _c = c;
            UseSystemColors = false;
        }

        private Color Hover => AppTheme.Blend(_c.Surface, _c.OnSurface, 0.08);

        public override Color MenuStripGradientBegin => _c.Surface;
        public override Color MenuStripGradientEnd => _c.Surface;
        public override Color StatusStripGradientBegin => _c.SurfaceContainer;
        public override Color StatusStripGradientEnd => _c.SurfaceContainer;
        public override Color ToolStripDropDownBackground => _c.SurfaceContainer;
        public override Color ImageMarginGradientBegin => _c.SurfaceContainer;
        public override Color ImageMarginGradientMiddle => _c.SurfaceContainer;
        public override Color ImageMarginGradientEnd => _c.SurfaceContainer;
        public override Color MenuBorder => _c.OutlineVariant;
        public override Color MenuItemBorder => Hover;
        public override Color MenuItemSelected => Hover;
        public override Color MenuItemSelectedGradientBegin => Hover;
        public override Color MenuItemSelectedGradientEnd => Hover;
        public override Color MenuItemPressedGradientBegin => _c.SurfaceContainer;
        public override Color MenuItemPressedGradientMiddle => _c.SurfaceContainer;
        public override Color MenuItemPressedGradientEnd => _c.SurfaceContainer;
        public override Color ButtonSelectedHighlight => Hover;
        public override Color ButtonSelectedGradientBegin => Hover;
        public override Color ButtonSelectedGradientEnd => Hover;
        public override Color ButtonSelectedBorder => Hover;
        public override Color SeparatorDark => _c.OutlineVariant;
        public override Color SeparatorLight => _c.OutlineVariant;
        public override Color ToolStripBorder => _c.Surface;
    }
}
