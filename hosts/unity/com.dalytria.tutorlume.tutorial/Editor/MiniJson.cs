// Minimal JSON reader/writer (objects, lists, strings, doubles, bools, null) for the adapter and the native bridge.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;

namespace Tutorlume.Tutorials.Editor
{
    public static class MiniJson
    {
        public static object Parse(string text)
        {
            var parser = new Parser(text);
            var value = parser.ParseValue();
            parser.SkipSpace();
            if (!parser.AtEnd) throw new FormatException("Unexpected trailing characters in JSON.");
            return value;
        }

        public static string Serialize(object value)
        {
            var sb = new StringBuilder();
            Write(sb, value);
            return sb.ToString();
        }

        static void Write(StringBuilder sb, object value)
        {
            switch (value)
            {
                case null: sb.Append("null"); break;
                case bool b: sb.Append(b ? "true" : "false"); break;
                case string s: WriteString(sb, s); break;
                case int i: sb.Append(i.ToString(CultureInfo.InvariantCulture)); break;
                case long l: sb.Append(l.ToString(CultureInfo.InvariantCulture)); break;
                case float f: sb.Append(((double)f).ToString("R", CultureInfo.InvariantCulture)); break;
                case double d:
                    if (double.IsNaN(d) || double.IsInfinity(d)) sb.Append("null");
                    else sb.Append(d.ToString("R", CultureInfo.InvariantCulture));
                    break;
                case IDictionary<string, object> dict:
                    sb.Append('{');
                    bool first = true;
                    foreach (var kv in dict)
                    {
                        if (!first) sb.Append(',');
                        first = false;
                        WriteString(sb, kv.Key);
                        sb.Append(':');
                        Write(sb, kv.Value);
                    }
                    sb.Append('}');
                    break;
                case IEnumerable<object> list:
                    sb.Append('[');
                    bool firstItem = true;
                    foreach (var item in list)
                    {
                        if (!firstItem) sb.Append(',');
                        firstItem = false;
                        Write(sb, item);
                    }
                    sb.Append(']');
                    break;
                default: WriteString(sb, value.ToString()); break;
            }
        }

        static void WriteString(StringBuilder sb, string s)
        {
            sb.Append('"');
            foreach (var c in s)
            {
                switch (c)
                {
                    case '"': sb.Append("\\\""); break;
                    case '\\': sb.Append("\\\\"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    default:
                        if (c < 0x20) sb.Append("\\u").Append(((int)c).ToString("x4"));
                        else sb.Append(c);
                        break;
                }
            }
            sb.Append('"');
        }

        sealed class Parser
        {
            readonly string _t;
            int _p;
            public Parser(string text) { _t = text ?? ""; }
            public bool AtEnd => _p >= _t.Length;
            public void SkipSpace() { while (_p < _t.Length && char.IsWhiteSpace(_t[_p])) _p++; }

            public object ParseValue()
            {
                SkipSpace();
                if (AtEnd) throw new FormatException("Unexpected end of JSON.");
                char c = _t[_p];
                if (c == '{') return ParseObject();
                if (c == '[') return ParseArray();
                if (c == '"') return ParseString();
                if (Match("true")) return true;
                if (Match("false")) return false;
                if (Match("null")) return null;
                return ParseNumber();
            }

            bool Match(string word)
            {
                if (string.CompareOrdinal(_t, _p, word, 0, word.Length) != 0) return false;
                _p += word.Length;
                return true;
            }

            Dictionary<string, object> ParseObject()
            {
                var result = new Dictionary<string, object>();
                _p++;
                SkipSpace();
                if (_p < _t.Length && _t[_p] == '}') { _p++; return result; }
                while (true)
                {
                    SkipSpace();
                    if (AtEnd || _t[_p] != '"') throw new FormatException("Expected a string key.");
                    string key = ParseString();
                    SkipSpace();
                    if (AtEnd || _t[_p] != ':') throw new FormatException("Expected ':'.");
                    _p++;
                    result[key] = ParseValue();
                    SkipSpace();
                    if (AtEnd) throw new FormatException("Unterminated object.");
                    if (_t[_p] == ',') { _p++; continue; }
                    if (_t[_p] == '}') { _p++; return result; }
                    throw new FormatException("Expected ',' or '}'.");
                }
            }

            List<object> ParseArray()
            {
                var result = new List<object>();
                _p++;
                SkipSpace();
                if (_p < _t.Length && _t[_p] == ']') { _p++; return result; }
                while (true)
                {
                    result.Add(ParseValue());
                    SkipSpace();
                    if (AtEnd) throw new FormatException("Unterminated array.");
                    if (_t[_p] == ',') { _p++; continue; }
                    if (_t[_p] == ']') { _p++; return result; }
                    throw new FormatException("Expected ',' or ']'.");
                }
            }

            string ParseString()
            {
                var sb = new StringBuilder();
                _p++;
                while (true)
                {
                    if (AtEnd) throw new FormatException("Unterminated string.");
                    char c = _t[_p++];
                    if (c == '"') return sb.ToString();
                    if (c != '\\') { sb.Append(c); continue; }
                    if (AtEnd) throw new FormatException("Unterminated escape.");
                    char e = _t[_p++];
                    switch (e)
                    {
                        case '"': sb.Append('"'); break;
                        case '\\': sb.Append('\\'); break;
                        case '/': sb.Append('/'); break;
                        case 'b': sb.Append('\b'); break;
                        case 'f': sb.Append('\f'); break;
                        case 'n': sb.Append('\n'); break;
                        case 'r': sb.Append('\r'); break;
                        case 't': sb.Append('\t'); break;
                        case 'u':
                            if (_p + 4 > _t.Length) throw new FormatException("Truncated \\u escape.");
                            sb.Append((char)Convert.ToInt32(_t.Substring(_p, 4), 16));
                            _p += 4;
                            break;
                        default: throw new FormatException("Invalid escape.");
                    }
                }
            }

            double ParseNumber()
            {
                int start = _p;
                while (_p < _t.Length && "+-0123456789.eE".IndexOf(_t[_p]) >= 0) _p++;
                if (start == _p) throw new FormatException("Unexpected character '" + _t[_p] + "'.");
                return double.Parse(_t.Substring(start, _p - start), CultureInfo.InvariantCulture);
            }
        }
    }
}
