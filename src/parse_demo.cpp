#include<iostream>
#include<tree_sitter/api.h>
#include<cstdlib>
#include<cstring>
extern "C" const TSLanguage* tree_sitter_cpp();  //tells this function was compiled as C
int main(){
    const char* code= "int add(int a,int b){return a+b;}";
    TSParser*parser=ts_parser_new();
    ts_parser_set_language(parser, tree_sitter_cpp());
    TSTree* tree= ts_parser_parse_string(parser,nullptr,code,strlen(code));
    TSNode root= ts_tree_root_node(tree);
    char *text=ts_node_string(root);
    printf("%s\n",text);
    free(text);
    ts_tree_delete(tree);
    ts_parser_delete(parser);
    return 0;

}