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
namespace fs= std::filesystem;
std::map<std::string, std::set<std::string>> callers;
extern "C" const TSLanguage* tree_sitter_cpp();  //tells this function was compiled as C

std::string text(TSNode n, const char* src){
    uint32_t start=ts_node_start_byte(n);
    uint32_t end=ts_node_end_byte(n);
    return std::string(src+ start,end -start);
}

//recursive func that prints every node's type
void walk(TSNode node, const char* src, std::string current) {
    std::string type=ts_node_type(node);
    if(type=="function_definition"){
      TSNode d = ts_node_child_by_field_name(node, "declarator", 10);
        while (!ts_node_is_null(d) &&
               strcmp(ts_node_type(d), "function_declarator") != 0) {
            d = ts_node_child_by_field_name(d, "declarator", 10);
        }
        if (!ts_node_is_null(d)) {
            TSNode name = ts_node_child_by_field_name(d, "declarator", 10);
            if (!ts_node_is_null(name)) {
                current = text(name, src);
            }
        }
    }
    
    if(type== "call_expression"){
        TSNode fn = ts_node_child_by_field_name(node, "function", 8);
        if (!ts_node_is_null(fn) &&
            strcmp(ts_node_type(fn), "identifier") == 0 && !current.empty()) {
            callers[text(fn, src)].insert(current);
        }
    }
        
    uint32_t i=0;
    uint32_t count= ts_node_child_count(node);
    while(i<count){
        TSNode child= ts_node_child(node, i);
        walk(child, src, current);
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

    printf("changing '%s' can affect %zu functions:\n", target.c_str(), dist.size() - 1);
    for (const auto& [name, d] : dist) {
        if (d > 0) printf("  distance %d: %s\n", d, name.c_str());
    }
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
        walk(ts_tree_root_node(tree), src.c_str(), "");
        ts_tree_delete(tree);
        files++;
    }

    printf("\nscanned %d files, %zu distinct called names\n", files, callers.size());
    if(argc >=3) impact(argv[2]);
    ts_parser_delete(parser);
    return 0;
}