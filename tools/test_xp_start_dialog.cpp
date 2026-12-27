// SPDX-License-Identifier: GPL-2.0-or-later
// Start panel helpers, using only a disposable in-memory Files volume.
#include "xp_start_dialog.h"
#include "dialog_template.h"
#include <cassert>
#include <cstring>

int main()
{
    using namespace XpStart;
    for (bool help : {true,false}) {
        DialogResource::Template dialog;
        const auto data = DialogTemplate(help);
        assert(dialog.Parse(data.data(),data.size()));
        assert(dialog.count == (help ? 5u : 9u));
        assert(!strcmp(dialog.title,help ? HelpTitle : SearchTitle));
        assert(dialog.items[dialog.count-1].id == CloseButton);
        assert(dialog.items[help ? 2 : 5].id == List);
    }
    {
        DialogResource::Template pane;
        const auto data = DialogTemplate(false,true);
        assert(pane.Parse(data.data(),data.size()));
        assert((pane.style & 0xd0000400u) == 0x50000400u && pane.extended == 0x10000);
        assert(!strcmp(pane.title,"Search") && pane.count == 9);
        const unsigned ids[] = {QueryLabel, Query, DirectoryLabel, Directory, SearchButton,
                                OpenButton, Status, List, Subfolders};
        for (unsigned i=0; i<pane.count; ++i) {
            const auto &item=pane.items[i];
            assert(item.id==ids[i] && item.x>=0 && item.y>=0);
            assert(item.x+item.width<=pane.width && item.y+item.height<=pane.height);
        }
        assert(!strcmp(pane.items[3].title,"C:\\"));
    }
    Topic topic;
    const char lesson[] =
        "<P CLASS=\"body_header\"> Topic </P>\n<P CLASS=\"body_text\">First&nbsp;line"
        "<BR>second &amp; third<LI>item</LI></P><A href=\"later\">Next</A>";
    assert(topic.Parse(lesson));
    assert(topic.title == "Topic" && topic.body == "First line\r\nsecond & third\r\n  - item");
    assert(!topic.Parse("<P CLASS=\"body_header\">Broken"));
    assert(!topic.Parse("<P CLASS=\"body_header\">Topic</P>"));
    Files::Configure(1024,1024*1024);
    Files::Store store;
    Files::Session files(store);
    assert(!store.MakeDirectory("C:\\Fixture"));
    assert(!store.MakeDirectory("C:\\Fixture\\Nested"));
    assert(!store.Seed("C:\\Fixture\\Nested\\Test Name.txt","item",4));
    assert(!store.Seed("C:\\Fixture\\Hidden.txt","item",4));
    assert(!store.Attributes("C:\\Fixture\\Hidden.txt",2));
    assert(!store.Seed("C:\\Test Name.txt","item",4));
    char doc[260]{};
    constexpr auto folder = "C:\\Fixture\\Nested";
    assert(RecentDocument(files,"\"C:\\WINDOWS\\notepad.exe\" C:\\Fixture\\Nested\\Test Name.txt","",doc));
    assert(!strcmp(doc,"C:\\Fixture\\Nested\\Test Name.txt"));
    assert(RecentDocument(files,"notepad \"Test Name.txt\"",folder,doc));
    assert(!strcmp(doc,"C:\\Fixture\\Nested\\Test Name.txt"));
    assert(RecentDocument(files,"notepad.exe  C:\\Test Name.txt   ",folder,doc));
    assert(!strcmp(doc,"C:\\Test Name.txt"));
    for (auto input : {"notepad", "notepad /p Test Name.txt", "notepad C:\\Fixture\\Hidden.txt",
                       "notepad C:\\Missing.txt", "notepad D:\\Test Name.txt",
                       "notepad \"Test Name.txt\" other.txt", "notepad \\\\server\\Name.txt",
                       "notepad \"Test Name.txt", "notepad \"\"", "notepad C:\\*.txt",
                       "notepad C:\\Fixture", "notepad \"C:\\Test Name.txt\" /p"})
        assert(!RecentDocument(files,input,folder,doc));
    Search query;
    assert(!query.Begin(files,"C:\\Missing","*.txt"));
    assert(!query.Begin(files,"C:\\Test Name.txt","*"));
    assert(!query.Begin(files,"C:\\","..\\*.txt"));
    assert(!query.Begin(files,"D:\\","*.txt"));
    assert(!query.Begin(files,"\\\\server\\folder","*"));
    assert(query.Begin(files,"C:\\Fixture","*.txt",false));
    while (query.depth) query.Next(store,[](const char *) { return true; });
    assert(!query.matches && !query.truncated);
    for (const char *filter : {"*.txt","test nam","TE?? name.txt"}) {
        assert(query.Begin(files,"C:\\Fixture",filter));
        std::vector<std::string> results;
        while (query.depth) query.Next(store,[&](const char *p){ results.emplace_back(p); return true; });
        assert(query.matches == 1 && !query.truncated && results.size() == 1);
        assert(results.front() == "C:\\Fixture\\Nested\\Test Name.txt");
    }
    assert(query.Begin(files,"C:\\Fixture","none.any"));
    query.Next(store,[](const char *){ return false; });
    assert(!query.matches && !query.depth && !query.truncated);
    assert(query.Begin(files,"C:\\Fixture","*.txt"));
    query.Next(store,[](const char *){ return false; });
    assert(!query.matches && !query.depth && query.truncated);
    char path[80];
    for (unsigned i=0; i<501; ++i) {
        snprintf(path,sizeof path,"C:\\Fixture\\Check %u.txt",i);
        assert(!store.Seed(path,"x",1));
    }
    assert(query.Begin(files,"C:\\Fixture","Check"));
    const auto add = [](const char *) { return true; };
    query.Next(store,add);
    assert(query.depth && query.matches && query.matches <= 256);
    while (query.depth) query.Next(store,add);
    assert(query.Valid() && query.truncated && query.matches == Search::MaxMatches);
    ++query.matches;
    assert(!query.Valid());
    query = {};
    query.depth = Search::MaxDepth + 1;
    assert(!query.Valid());
    query = {};
    memset(query.pattern,'x',sizeof query.pattern);
    assert(!query.Valid());
}
