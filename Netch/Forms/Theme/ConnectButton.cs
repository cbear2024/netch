using System.ComponentModel;
using System.Drawing.Drawing2D;

namespace Netch.Forms.Theme;

public enum ConnectLook
{
    Idle,
    Busy,
    Connected,
    Failed
}

/// <summary>
///     Hiddify's round connect button: a filled circle in the state colour with a power glyph, and the
///     button's text (Start / Stop / ...) underneath. It is a <see cref="Button" />, so <c>Text</c>,
///     <c>Enabled</c>, <c>Click</c> and <c>PerformClick</c> work as before.
/// </summary>
[DesignerCategory("Code")]
public sealed class ConnectButton : Button
{
    private const int CaptionHeight = 28;
    private ConnectLook _look = ConnectLook.Idle;
    private bool _hover;
    private bool _pressed;

    public ConnectButton()
    {
        SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw |
                 ControlStyles.SupportsTransparentBackColor,
            true);

        FlatStyle = FlatStyle.Flat;
        FlatAppearance.BorderSize = 0;
        Cursor = Cursors.Hand;
        Font = AppTheme.Title;
    }

    [DefaultValue(ConnectLook.Idle)]
    public ConnectLook Look
    {
        get => _look;
        set
        {
            _look = value;
            Invalidate();
        }
    }

    private Rectangle Circle
    {
        get
        {
            var d = Math.Max(16, Math.Min(Width, Height - CaptionHeight) - 4);
            return new Rectangle((Width - d) / 2, 2, d, d);
        }
    }

    protected override void OnMouseEnter(EventArgs e)
    {
        _hover = true;
        Invalidate();
        base.OnMouseEnter(e);
    }

    protected override void OnMouseLeave(EventArgs e)
    {
        _hover = _pressed = false;
        Invalidate();
        base.OnMouseLeave(e);
    }

    protected override void OnMouseDown(MouseEventArgs mevent)
    {
        _pressed = true;
        Invalidate();
        base.OnMouseDown(mevent);
    }

    protected override void OnMouseUp(MouseEventArgs mevent)
    {
        _pressed = false;
        Invalidate();
        base.OnMouseUp(mevent);
    }

    protected override void OnEnabledChanged(EventArgs e)
    {
        Invalidate();
        base.OnEnabledChanged(e);
    }

    protected override void OnTextChanged(EventArgs e)
    {
        Invalidate();
        base.OnTextChanged(e);
    }

    protected override void OnPaint(PaintEventArgs pevent)
    {
        var c = AppTheme.Colors;
        var g = pevent.Graphics;
        var back = Parent?.BackColor ?? c.Surface;
        g.Clear(back);
        g.SmoothingMode = SmoothingMode.AntiAlias;

        var color = _look switch
        {
            ConnectLook.Connected => c.Connected,
            ConnectLook.Busy => c.Busy,
            ConnectLook.Failed => c.Danger,
            _ => c.Idle
        };

        if (_hover || _pressed)
            color = AppTheme.Blend(color, c.OnStatus, _pressed ? 0.16 : 0.08);

        var circle = Circle;

        // soft halo, like the light round Hiddify's eclipse button
        using (var halo = new SolidBrush(AppTheme.WithAlpha(color, 40, back)))
            g.FillEllipse(halo, Rectangle.Inflate(circle, 2, 2));

        var inner = Rectangle.Inflate(circle, -6, -6);
        using (var brush = new SolidBrush(color))
            g.FillEllipse(brush, inner);

        // power glyph
        var glyph = inner.Width * 0.36f;
        var cx = inner.X + inner.Width / 2f;
        var cy = inner.Y + inner.Height / 2f + glyph * 0.06f;
        using (var pen = new Pen(c.OnStatus, Math.Max(2f, inner.Width / 18f)) { StartCap = LineCap.Round, EndCap = LineCap.Round })
        {
            g.DrawArc(pen, cx - glyph / 2, cy - glyph / 2, glyph, glyph, -60, 300);
            g.DrawLine(pen, cx, cy - glyph * 0.62f, cx, cy - glyph * 0.08f);
        }

        if (Focused && ShowFocusCues)
        {
            using var focus = new Pen(c.Primary, 2);
            g.DrawEllipse(focus, Rectangle.Inflate(circle, 1, 1));
        }

        var caption = new Rectangle(0, circle.Bottom + 4, Width, CaptionHeight - 4);
        TextRenderer.DrawText(g,
            Text,
            Font,
            caption,
            Enabled ? c.OnSurface : c.OnSurfaceVariant,
            TextFormatFlags.HorizontalCenter | TextFormatFlags.Top | TextFormatFlags.SingleLine);
    }
}
