#include<iostream>
#include<tree_sitter/api.h>
#include<cstdlib>
#include<cstring>
#include<cstdio>
extern "C" const TSLanguage* tree_sitter_cpp();  //tells this function was compiled as C



//recursive func that prints every node's type
void walk(TSNode node, const char* src) {
    if(strcmp(ts_node_type(node), "function_definition")==0){
        TSNode fdec1=ts_node_child_by_field_name(node, "declarator", 10);
        TSNode name=ts_node_child_by_field_name(fdec1, "declarator", 10);

        uint32_t start=ts_node_start_byte(name);
        uint32_t end=ts_node_end_byte(name);
        printf("%.*s at line %u\n", (int) (end-start), src+ start, ts_node_start_point(node).row+1);
    }
    uint32_t i=0;
    uint32_t count= ts_node_child_count(node);
    while(i<count){
        TSNode child= ts_node_child(node, i);
        walk(child, src);
        i++;
    }
}


int main(){
    const char* code= R"(
    int add(int a,int b){ return a+b;}
    int twice(int x){ return add(x, x);}
    void hello() {}
    )";
    TSParser*parser=ts_parser_new();
    ts_parser_set_language(parser, tree_sitter_cpp());
    TSTree* tree= ts_parser_parse_string(parser,nullptr,code,strlen(code));
    TSNode root= ts_tree_root_node(tree);

    walk(root,code);

    ts_tree_delete(tree);
    ts_parser_delete(parser);
    return 0;

}
