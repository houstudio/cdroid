/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <utils/pluralsmessageformatter.h>
#include <content/resources.h>
#include <cstdio>
#include <cstdlib>
#include <cctype>

namespace cdroid{

namespace {

/* Number rendering for '#': integral doubles print without a decimal tail
 * (ICU NumberFormat default), halves keep one digit. */
std::string renderNumber(double v) {
    char buf[32];
    if (v == (long long)v) snprintf(buf, sizeof(buf), "%lld", (long long)v);
    else snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

/* Index just past the '}' matching the '{' at open. Returns npos on
 * unbalanced input (the caller then treats the text literally). */
size_t matchingBrace(const std::string& s, size_t open) {
    int depth = 0;
    for (size_t i = open; i < s.size(); i++) {
        if (s[i] == '{') depth++;
        else if (s[i] == '}') {
            depth--;
            if (depth == 0) return i + 1;
        }
    }
    return std::string::npos;
}

std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

/* Format a MessageFormat-subset template against the arguments: '{name}'
 * substitution and, at most one level deep, the plural group
 * '{name, plural, =n{...} other{...}}'. */
std::string formatTemplate(const std::string& s,
        const std::map<std::string,double>& args) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] != '{') {
            out += s[i++];
            continue;
        }
        const size_t end = matchingBrace(s, i);
        if (end == std::string::npos) {   // unbalanced: keep literally
            out += s.substr(i);
            break;
        }
        const std::string body = s.substr(i + 1, end - i - 2);
        const size_t comma = body.find(',');
        if (comma == std::string::npos) {
            // simple '{name}' substitution
            auto it = args.find(trim(body));
            if (it != args.end()) out += renderNumber(it->second);
        } else {
            // group '{name, keyword, ...}' — only 'plural' is understood
            const std::string name = trim(body.substr(0, comma));
            std::string rest = body.substr(comma + 1);
            const size_t comma2 = rest.find(',');
            const std::string keyword = trim(rest.substr(0, comma2));
            rest = (comma2 == std::string::npos) ? "" : rest.substr(comma2 + 1);
            if (keyword != "plural") {   // unknown group: drop it
                i = end;
                continue;
            }
            auto it = args.find(name);
            const double n = (it != args.end()) ? it->second : 0;
            // Collect the '=n{...}' / 'other{...}' branches.
            std::string exactBranch, otherBranch;
            size_t j = 0;
            while (j < rest.size()) {
                while (j < rest.size() && isspace((unsigned char)rest[j])) j++;
                if (j >= rest.size()) break;
                const size_t brace = rest.find('{', j);
                if (brace == std::string::npos) break;
                const std::string selector = trim(rest.substr(j, brace - j));
                const size_t bend = matchingBrace(rest, brace);
                if (bend == std::string::npos) break;
                const std::string branch = rest.substr(brace + 1, bend - brace - 2);
                if (selector.rfind("=", 0) == 0) {
                    if (atof(selector.c_str() + 1) == n) exactBranch = branch;
                } else if (selector == "other") {
                    otherBranch = branch;
                }
                j = bend;
            }
            const std::string branch = !exactBranch.empty() ? exactBranch : otherBranch;
            // Inside a branch '#' is the plural number; '{name}' keeps
            // substituting (one recursion level is all the templates use).
            std::string inner;
            for (size_t k = 0; k < branch.size(); k++) {
                if (branch[k] == '#') {
                    inner += renderNumber(n);
                } else {
                    inner += branch[k];
                }
            }
            out += formatTemplate(inner, args);
        }
        i = end;
    }
    return out;
}

} // namespace

std::string PluralsMessageFormatter::format(Resources& res,
        const std::map<std::string,double>& arguments, int messageId) {
    return formatTemplate(res.getString(messageId), arguments);
}

}/*endof namespace*/
