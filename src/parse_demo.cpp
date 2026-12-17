#include<tree_sitter/api.h>
#include<cstring>
#include<cstdio>
#include<cstdint>
#include<filesystem>
#include<fstream>
#include<sstream>
#include<string>
namespace fs= std::filesystem;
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
                printf("function %s at line %u\n", current.c_str(),
                       ts_node_start_point(node).row + 1);
            }
        }
    }
    
    if(type== "call_expression"){
        TSNode fn = ts_node_child_by_field_name(node, "function", 8);
        if (!ts_node_is_null(fn) &&
            strcmp(ts_node_type(fn), "identifier") == 0) {
            printf("%s -> %s\n", current.c_str(), text(fn, src).c_str());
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

        printf("== %s\n", entry.path().string().c_str());
        TSTree* tree = ts_parser_parse_string(parser, nullptr, src.c_str(),
                                              (uint32_t)src.size());
        walk(ts_tree_root_node(tree), src.c_str(), "");
        ts_tree_delete(tree);
        files++;
    }

    printf("\nscanned %d files\n", files);
    ts_parser_delete(parser);
    return 0;
}