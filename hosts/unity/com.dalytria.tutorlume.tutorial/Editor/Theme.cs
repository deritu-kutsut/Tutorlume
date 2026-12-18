// Look of the tutorial panel: the Tutorlume palette, Nunito and rounded cards with chunky buttons.
using UnityEditor;
using UnityEngine;

namespace Tutorlume.Tutorials.Editor
{
    sealed class Theme
    {
        public static readonly Color Background = Hex(0x07171f), Card = Hex(0x0c2330), Raised = Hex(0x223946),
            Border = Hex(0x234d65), Text = Hex(0xeafbff), Muted = Hex(0x93a9b1), Accent = Hex(0x22d3c5),
            OnAccent = Hex(0x062a27), AccentShadow = Hex(0x12897f), Danger = Hex(0xff6b8a);

        const string FontFolder = "Packages/com.dalytria.tutorlume.tutorial/Editor/Fonts/";

        public readonly GUIStyle Heading, Title, Step, Body, Small, Label, CardBox, HintBox, ErrorBox,
            Primary, Secondary, Field, Chip;

        public Theme()
        {
            Font regular = Load("Regular"), bold = Load("Bold"), extra = Load("ExtraBold");
            Heading = Label_(extra, 16, Accent, TextAnchor.MiddleCenter);
            Title = Label_(extra, 18, Text);
            Step = Label_(bold, 11, Muted, TextAnchor.MiddleCenter);
            Body = Label_(regular, 13, Text);
            Small = Label_(regular, 12, Muted);
            Label = Label_(bold, 12, Muted, TextAnchor.MiddleLeft);
            CardBox = Box(Rounded(Card, Border, 0), new RectOffset(14, 14, 12, 14));
            HintBox = Box(HintTexture(), new RectOffset(14, 10, 8, 8));
            ErrorBox = Box(Rounded(Card, Danger, 0), new RectOffset(14, 14, 12, 12));
            Primary = Chunky(extra, Rounded(Accent, AccentShadow, 3, AccentShadow), OnAccent);
            Secondary = Chunky(extra, Rounded(Card, Border, 3, Border), Text);
            Field = Chunky(bold, Rounded(Raised, Border, 0), Text);
            Field.fontSize = 12;
            Field.fixedHeight = 24;
            Field.alignment = TextAnchor.MiddleLeft;
            Chip = new GUIStyle(Field) { alignment = TextAnchor.MiddleCenter };
            var on = Rounded(Accent, AccentShadow, 0);
            Chip.onNormal.background = Chip.onHover.background = Chip.onActive.background = on;
            Chip.onNormal.textColor = Chip.onHover.textColor = Chip.onActive.textColor = OnAccent;
        }

        public static void Fill(Rect rect, Color color) => EditorGUI.DrawRect(rect, color);

        static Color Hex(int rgb) => new Color32((byte)(rgb >> 16), (byte)(rgb >> 8), (byte)rgb, 255);

        static Font Load(string weight) => AssetDatabase.LoadAssetAtPath<Font>(FontFolder + "Nunito-" + weight + ".ttf");

        static GUIStyle Label_(Font font, int size, Color color, TextAnchor anchor = TextAnchor.UpperLeft)
        {
            var style = new GUIStyle { font = font, fontSize = size, alignment = anchor, wordWrap = true, richText = true, margin = new RectOffset(2, 2, 2, 4) };
            style.normal.textColor = color;
            return style;
        }

        static GUIStyle Box(Texture2D texture, RectOffset padding)
        {
            var style = new GUIStyle { padding = padding, margin = new RectOffset(0, 0, 6, 6), border = new RectOffset(12, 12, 12, 12) };
            style.normal.background = texture;
            return style;
        }

        static GUIStyle Chunky(Font font, Texture2D texture, Color color)
        {
            var style = new GUIStyle
            {
                font = font, fontSize = 13, alignment = TextAnchor.MiddleCenter, fixedHeight = 36, clipping = TextClipping.Clip,
                border = new RectOffset(11, 11, 10, 13), padding = new RectOffset(10, 10, 2, 4), margin = new RectOffset(3, 3, 3, 3),
            };
            style.normal.background = style.hover.background = style.active.background = style.focused.background = texture;
            style.normal.textColor = style.focused.textColor = color;
            style.hover.textColor = style.active.textColor = Color.Lerp(color, Color.white, 0.5f);
            return style;
        }

        // A 32x32 rounded rectangle with a 1px border and an optional darker strip along the bottom.
        static Texture2D Rounded(Color fill, Color border, int depth, Color shadow = default)
        {
            const int size = 32, radius = 10;
            var texture = New(size);
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    float face = Coverage(x, y - depth, size, size - depth, radius);
                    float inner = Coverage(x - 1, y - depth - 1, size - 2, size - depth - 2, radius - 1);
                    float all = Coverage(x, y, size, size, radius);
                    var color = Color.Lerp(shadow, Color.Lerp(border, fill, inner), face);
                    color.a = Mathf.Max(face, depth > 0 ? all : 0);
                    texture.SetPixel(x, y, color);
                }
            texture.Apply();
            return texture;
        }

        // A card with an accent bar on its left edge.
        static Texture2D HintTexture()
        {
            var texture = New(32);
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 32; x++)
                {
                    var color = x < 3 ? Accent : Raised;
                    color.a = Coverage(x, y, 32, 32, 6);
                    texture.SetPixel(x, y, color);
                }
            texture.Apply();
            return texture;
        }

        static Texture2D New(int size) => new Texture2D(size, size, TextureFormat.RGBA32, false) { hideFlags = HideFlags.HideAndDontSave };

        static float Coverage(int x, int y, int width, int height, float radius)
        {
            if (x < 0 || y < 0 || x >= width || y >= height) return 0;
            float dx = Mathf.Max(radius - (x + 0.5f), (x + 0.5f) - (width - radius), 0);
            float dy = Mathf.Max(radius - (y + 0.5f), (y + 0.5f) - (height - radius), 0);
            return Mathf.Clamp01(radius + 0.5f - Mathf.Sqrt(dx * dx + dy * dy));
        }
    }
}
