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

struct Call { 
    std::string caller; std::string callee; 
    bool plain;
    std::string recv_type;
    std::string recv_name;
};
std::map<std::string, std::string> cur_vars;                              // variables in the current function
std::map<std::string, std::map<std::string, std::string>> fields;        // class -> (field -> type)
std::vector<Call> calls;                                  // raw calls, linked later
std::map<std::string, std::set<std::string>> ids_by_name; // "size" -> {"A::size","B::size"}

std::string owner_of(const std::string& id) {             // "A::f" -> "A", "f" -> ""
    size_t p = id.rfind("::");
    return p == std::string::npos ? "" : id.substr(0, p);
}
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

// Variable name from a declarator: "*mem = x" -> "mem". "" if it isn't a variable.
std::string var_name(TSNode d, const char* src) {
    while (!ts_node_is_null(d)) {
        std::string t = ts_node_type(d);
        if (t == "identifier" || t == "field_identifier") return text(d, src);
        if (t == "init_declarator" || t == "pointer_declarator" || t == "array_declarator") {
            d = ts_node_child_by_field_name(d, "declarator", 10);
        } else if (t == "reference_declarator") {
            uint32_t n = ts_node_named_child_count(d);   // this node has no field name
            if (n == 0) return "";
            d = ts_node_named_child(d, n - 1);
        } else {
            return "";
        }
    }
    return "";
}

// Type name of a declaration ("const MemTable* x" -> "MemTable"). "" for auto/unknown.
std::string type_of_decl(TSNode node, const char* src) {
    TSNode t = ts_node_child_by_field_name(node, "type", 4);
    if (ts_node_is_null(t)) return "";
    std::string ty = ts_node_type(t);
    if (ty == "type_identifier" || ty == "qualified_identifier") return bare_name(t, src);
    return "";
}


//recursive func that prints every node's type
void walk(TSNode node, const char* src, const std::string& file, std::string current, std::string cls) {
    std::string type = ts_node_type(node);

    if(type == "class_specifier" || type=="struct_specifier"){
        TSNode n= ts_node_child_by_field_name(node, "name", 4);
        if(!ts_node_is_null(n)) cls= bare_name(n,src);
    }
    if (type == "declaration" || type == "parameter_declaration" ||
        type == "field_declaration") {
        std::string ty = type_of_decl(node, src);
        std::string v = var_name(ts_node_child_by_field_name(node, "declarator", 10), src);
        if (!ty.empty() && !v.empty()) {
            if (type == "field_declaration") {
                if (!cls.empty()) fields[cls][v] = ty;
            } else {
                cur_vars[v] = ty;
            }
        }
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
                std::string base = bare_name(name, src);
                current = owner.empty()? base: owner + "::"+ base;
                Def def;
                def.file = file;
                def.start_line = ts_node_start_point(node).row + 1;
                def.end_line = ts_node_end_point(node).row + 1;
                def.cls = owner;
                defs[current].push_back(def);
                ids_by_name[base].insert(current);
            }
        }
    }

    if (type == "call_expression" && !current.empty()) {
        TSNode fn = ts_node_child_by_field_name(node, "function", 8);
        std::string callee= call_name(fn, src);
        if(!callee.empty()){
            bool plain=strcmp(ts_node_type(fn), "identifier")==0;
            std::string rname, rtype;
            if(strcmp(ts_node_type(fn), "field_expression")==0){
                TSNode a= ts_node_child_by_field_name(fn, "argument", 8);
                if (!ts_node_is_null(a) && strcmp(ts_node_type(a), "identifier") == 0) {
                    rname = text(a, src);
                    auto it = cur_vars.find(rname);
                    if (it != cur_vars.end()) rtype = it->second;
                }
            }
            calls.push_back({current, callee, plain , rtype , rname});
        

        }
        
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
void resolve() {
    for (const Call& c : calls) {
        auto it = ids_by_name.find(c.callee);
        if (it == ids_by_name.end()) continue;

        // Receiver type: a local/parameter, else a field of the caller's class.
        std::string recv = c.recv_type;
        if (recv.empty() && !c.recv_name.empty()) {
            auto f = fields.find(owner_of(c.caller));
            if (f != fields.end()) {
                auto v = f->second.find(c.recv_name);
                if (v != f->second.end()) recv = v->second;
            }
        }
        if (!recv.empty()) {
            std::string typed = recv + "::" + c.callee;
            if (it->second.count(typed)) { callers[typed].insert(c.caller); continue; }
        }

        std::string own = owner_of(c.caller);
        if (c.plain && !own.empty()) {
            std::string same = own + "::" + c.callee;
            if (it->second.count(same)) { callers[same].insert(c.caller); continue; }
        }
        for (const std::string& id : it->second) callers[id].insert(c.caller);
    }
    
}


void impact_from(const std::vector<std::string>& starts, const std::string& label) {
    std::map<std::string, int> dist;
    std::queue<std::string> q;
    for (const auto& s : starts) { dist[s] = 0; q.push(s); }

    while (!q.empty()) {
        std::string f = q.front();
        q.pop();
        auto it = callers.find(f);
        if (it == callers.end()) continue;
        for (const auto& c : it->second) {
            if (dist.count(c)) continue;
            dist[c] = dist[f] + 1;
            q.push(c);
        }
    }

    printf("'%s' matches %zu definition(s)\n", label.c_str(), starts.size());
    printf("changing it can affect %zu functions:\n", dist.size() - starts.size());

    std::vector<std::pair<int, std::string>> rows;
    for (const auto& [name, d] : dist) {
        if (d > 0) rows.push_back({d, name});
    }
    std::sort(rows.begin(), rows.end());

    for (const auto& [d, name] : rows) {
        printf("  distance %d: %s", d, name.c_str());
        auto it = defs.find(name);
        if (it != defs.end()) {
            const Def& first = it->second[0];
            printf("  (%s:%u", fs::path(first.file).filename().string().c_str(),
                   first.start_line);
            if (it->second.size() > 1) printf(", +%zu overloads", it->second.size() - 1);
            printf(")");
        }
        printf("\n");
    }
}

void impact(const std::string& target) {
    std::vector<std::string> starts;
    if (target.find("::") != std::string::npos && defs.count(target)) {
        starts.push_back(target);                    // exact: "Class::name"
    } else {
        auto it = ids_by_name.find(target);          // bare name: every match
        if (it != ids_by_name.end()) starts.assign(it->second.begin(), it->second.end());
    }
    if (starts.empty()) { printf("'%s' is not defined in the scanned code\n", target.c_str()); return; }
    impact_from(starts, target);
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
    for (const auto& name : changed) impact_from({name}, name);
}

// Prints every function (D lines) and every call edge (E lines), tab-separated.
void dump() {
    for (const auto& [id, list] : defs)
        for (const Def& d : list)
            printf("D\t%s\t%s\t%u\t%u\n", id.c_str(), d.file.c_str(),
                   d.start_line, d.end_line);
    for (const auto& [callee, set] : callers)
        for (const auto& caller : set)
            printf("E\t%s\t%s\n", callee.c_str(), caller.c_str());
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
    resolve();

    printf("\nscanned %d files, %zu distinct called names\n", files, callers.size());
    if(argc >=3){
        std::string a = argv[2];
        if(a == "--diff") diff_mode(argv[1]);
        else if (a == "--dump") dump();
        else impact(a);


    }
    ts_parser_delete(parser);
    return 0;
}