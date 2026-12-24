#include<tree_sitter/api.h>
#include<cstring>
#include<cstdio>
#include<cstdint>
#include<filesystem>
#include<fstream>
#include<sstream>
#include<string>
#include<map>
#include<queue>
#include<set>
#include<vector>
#include<algorithm>
#include<utility>
namespace fs= std::filesystem;
std::map<std::string, std::set<std::string>> callers;
struct Def{
    std::string file;
    uint32_t start_line;
    uint32_t end_line;
    std::string cls;
};
std::map<std::string, std::vector<Def>> defs;     //name- every definition with that name
extern "C" const TSLanguage* tree_sitter_cpp();  //tells this function was compiled as C

std::string text(TSNode n, const char* src){
    uint32_t start=ts_node_start_byte(n);
    uint32_t end=ts_node_end_byte(n);
    return std::string(src+ start,end -start);
}


// Digs out the plain name: "ns::f" -> "f", "find<int>" -> "find".
std::string bare_name(TSNode n, const char* src) {
    if (ts_node_is_null(n)) return "";
    std::string type = ts_node_type(n);
    if (type == "qualified_identifier" || type == "template_function" ||
        type == "template_method" || type== "template_type") {
        return bare_name(ts_node_child_by_field_name(n, "name", 4), src);
    }
    return text(n, src);
}

// Name of the function being called, or "" if we can't tell.
std::string call_name(TSNode fn, const char* src) {
    if (ts_node_is_null(fn)) return "";
    std::string type = ts_node_type(fn);
    if (type == "identifier") return text(fn, src);
    if (type == "field_expression") {
        TSNode f = ts_node_child_by_field_name(fn, "field", 5);
        return bare_name(f, src);
    }
    if (type == "qualified_identifier" || type == "template_function")
        return bare_name(fn, src);
    return "";
}

//recursive func that prints every node's type
void walk(TSNode node, const char* src, const std::string& file, std::string current, std::string cls) {
    std::string type = ts_node_type(node);

    if(type == "class_specifier" || type=="struct_specifier"){
        TSNode n= ts_node_child_by_field_name(node, "name", 4);
        if(!ts_node_is_null(n)) cls= bare_name(n,src);
    }

    if (type == "function_definition") {
        TSNode d = ts_node_child_by_field_name(node, "declarator", 10);
        while (!ts_node_is_null(d) &&
               strcmp(ts_node_type(d), "function_declarator") != 0) {
            d = ts_node_child_by_field_name(d, "declarator", 10);
        }
        if (!ts_node_is_null(d)) {
            TSNode name = ts_node_child_by_field_name(d, "declarator", 10);
            if (!ts_node_is_null(name)) {
                std::string owner =cls;
                if(std:: string(ts_node_type(name))== "qualified_identifier"){
                    TSNode sc= ts_node_child_by_field_name(name,"scope",5);
                    if(!ts_node_is_null(sc)) owner= bare_name(sc, src);
                }
                current = bare_name(name, src);
                Def def;
                def.file = file;
                def.start_line = ts_node_start_point(node).row + 1;
                def.end_line = ts_node_end_point(node).row + 1;
                def.cls = owner;
                defs[current].push_back(def);
            }
        }
    }

    if (type == "call_expression" && !current.empty()) {
        TSNode fn = ts_node_child_by_field_name(node, "function", 8);
        std::string callee= call_name(fn, src);
        if(!callee.empty()) callers[callee].insert(current);
    }

    uint32_t count = ts_node_child_count(node);
    uint32_t i = 0;
    while (i < count) {
        TSNode child = ts_node_child(node, i);
        walk(child, src, file, current, cls);
        i++;
    }
}
bool read_file(const fs::path& path, std::string& out){
    std::ifstream in(path, std::ios::binary);
    if(!in) return false;
    std::stringstream ss;
    ss<<in.rdbuf();
    out= ss.str();
    return true;
}


bool is_cpp_file(const fs::path& path){
    std::string ext = path.extension().string();
    return ext== ".cpp" || ext==".cc" || ext == ".cxx" || ext == ".h"   || ext == ".hpp" || ext == ".hh";

}

// Prints everything that directly or indirectly calls `target`.
void impact(const std::string& target) {
    std::map<std::string, int> dist;      // function -> steps away from target
    std::queue<std::string> q;
    dist[target] = 0;
    q.push(target);

    while (!q.empty()) {
        std::string f = q.front();
        q.pop();
        auto it = callers.find(f);
        if (it == callers.end()) continue;      // nobody calls f
        for (const auto& c : it->second) {
            if (dist.count(c)) continue;        // already visited
            dist[c] = dist[f] + 1;
            q.push(c);
        }
    }
    auto td= defs.find(target);
    size_t target_defs =(td == defs.end())? 0: td->second.size();
    printf(" '%s' has %zu definition(s) sharing this name\n", target.c_str(), target_defs);
    printf("changing it can affect %zu functions:\n", dist.size() - 1);
    std::vector<std::pair<int, std::string>>rows;
    for (const auto& [name, d] : dist) {
        if (d > 0) rows.push_back({d, name});
    }
    std::sort(rows.begin(), rows.end());
    for (const auto& [d, name] : rows) {
        printf("  distance %d: %s", d, name.c_str());
        auto it = defs.find(name);
        if (it != defs.end()) {
            const Def& first = it->second[0];
            printf("  (%s:%u%s%s", fs::path(first.file).filename().string().c_str(),
                   first.start_line, first.cls.empty() ? "": ", in ", first.cls.c_str());
            if (it->second.size() > 1) {
                printf(", +%zu more with this name", it->second.size() - 1);
            }
            printf(")");
        }
        printf("\n");
    }
}

void diff_mode(const std::string& folder) {
    std::string cmd = "git -C '" + folder + "' diff -U0 --relative";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) { printf("could not run git\n"); return; }

    std::set<std::string> changed;   // names of changed functions
    std::string file;                // file the current diff section is about
    char line[4096];

    while (fgets(line, sizeof line, pipe)) {
        if (strncmp(line, "+++ ", 4) == 0) {
            // +++b/.. tells which file the next change belongs to
            if (strncmp(line, "+++ b/", 6) == 0) {
                file = line + 6;
                while (!file.empty() && (file.back() == '\n' || file.back() == '\r'))
                    file.pop_back();
            } else {
                file.clear();
            }
        } else if (strncmp(line, "@@", 2) == 0 && !file.empty()) {
            // "@@ -a,b +start,count @@": start and count
            const char* plus = strstr(line, " +");
            if (!plus) continue;
            unsigned start = 0, count = 1;
            int n = sscanf(plus + 2, "%u,%u", &start, &count);
            if (n == 1) count = 1;               // no count means 1 line
            unsigned lo = start;
            unsigned hi = start + (count > 0 ? count : 1) - 1;

            std::string full = (fs::path(folder) / file).lexically_normal().string();
            for (const auto& [name, list] : defs) {
                for (const Def& d : list) {
                    if (fs::path(d.file).lexically_normal().string() != full) continue;
                    if (d.start_line <= hi && d.end_line >= lo) changed.insert(name);
                }
            }
        }
    }
    pclose(pipe);

    if (changed.empty()) {
        printf("no changed functions found\n");
        return;
    }
    printf("changed functions:\n");
    for (const auto& name : changed) printf("  %s\n", name.c_str());
    printf("\n");
    for (const auto& name : changed) impact(name);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("usage: %s <folder>\n", argv[0]);
        return 1;
    }
    fs::path root = argv[1];

    TSParser* parser = ts_parser_new();
    ts_parser_set_language(parser, tree_sitter_cpp());

    int files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(
             root, fs::directory_options::skip_permission_denied)) {
        if (!entry.is_regular_file()) continue;
        if (!is_cpp_file(entry.path())) continue;

        std::string src;
        if (!read_file(entry.path(), src)) continue;
        TSTree* tree = ts_parser_parse_string(parser, nullptr, src.c_str(),
                                              (uint32_t)src.size());
        walk(ts_tree_root_node(tree), src.c_str(), entry.path().string(), "", "");
        ts_tree_delete(tree);
        files++;
    }

    printf("\nscanned %d files, %zu distinct called names\n", files, callers.size());
    if(argc >=3){
        if(std::string(argv[2])== "--diff") diff_mode(argv[1]);
        else impact(argv[2]);
    }
    ts_parser_delete(parser);
    return 0;
}