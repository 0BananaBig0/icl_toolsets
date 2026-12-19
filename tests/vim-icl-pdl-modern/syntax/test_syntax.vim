set nocompatible
set nomore
set noswapfile
set shiftwidth=3 tabstop=6 noexpandtab
if !empty($ICL_PDL_FALLBACK_FIRST)
  autocmd FileType pdl if empty(globpath(&runtimepath, 'syntax/pdl.vim')) | setlocal syntax=tcl | endif
endif
if empty($ICL_PDL_PLUG)
  execute 'set runtimepath^=' . fnameescape($ICL_PDL_PLUGIN)
  filetype plugin on
else
  execute 'source ' . fnameescape($ICL_PDL_PLUG)
  call plug#begin($ICL_PDL_TEMP . '/plugged')
  execute "Plug " . string($ICL_PDL_PLUGIN) . ", {'for': ['icl', 'pdl']}"
  call plug#end()
  if !empty($ICL_PDL_INSTALL)
    PlugInstall --sync
    call plug#end()
  endif
endif
syntax enable
" Match the toolset installer's fallback without masking this plugin.
if empty($ICL_PDL_FALLBACK_FIRST)
  autocmd FileType pdl if empty(globpath(&runtimepath, 'syntax/pdl.vim')) | setlocal syntax=tcl | endif
endif
highlight link iclTypeName Special

function! CheckGroup(line, word, group) abort
  let column = stridx(getline(a:line), a:word) + 1
  call assert_true(column > 0, a:word . ' exists')
  call assert_equal(a:group, synIDattr(synID(a:line, column, 1), 'name'), a:word)
endfunction

" PDL must load first too, without an earlier ICL buffer initializing the plugin.
execute 'edit ' . fnameescape($ICL_PDL_TEMP . '/example.pdl')
call assert_equal('pdl', &filetype)
call assert_equal('pdl', &syntax)
call assert_equal('pdl', get(b:, 'current_syntax', ''))
call assert_equal('# %s', &commentstring)
" The iRead option here is a highlighting probe, not a syntax-validity claim.
call setline(1, ['iWrite r 0xAA', 'set s "[iCall ns::proc]"',
      \ 'set s "[iRead r 0xAA -hex]"',
      \ 'set data "[iPDLLevel 1 -version STD_1687_2014]"',
      \ 'iNote "STD_1687_2014"',
      \ 'set data "[iNote "STD_1687_2014"]"'])
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(2, 'ns::proc', 'pdlProcedure')
call CheckGroup(3, '-hex', 'pdlOption')
call CheckGroup(4, '-version', 'pdlOption')
call CheckGroup(4, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(5, 'STD_1687_2014', 'tclString')
call CheckGroup(6, 'STD_1687_2014', 'tclString')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/example.icl')
call assert_equal('icl', &filetype, 'override builtin Clean association')
call assert_equal('icl', get(b:, 'current_syntax', ''))
call setline(1, ['Module DataOutPort {',
      \ '  DataOutPort result[7:0] { Source reg; }',
      \ "  ScanRegister reg[7:0] { ResetValue 8'hA5; }",
      \ '  Parameter width = $WIDTH;',
      \ '  Attribute note = "iWrite // Module";',
      \ '  // Module iWrite TODO',
      \ '  /* DataOutPort',
      \ '     iProc */',
      \ '  Instance child Of ns::Leaf;',
      \ '  Enum mode { Ready = 1; }',
      \ '  iWrite x 0xAA;',
      \ '}'])
call CheckGroup(1, 'Module', 'iclTypeKeyword')
call CheckGroup(1, 'DataOutPort', 'iclTypeName')
call assert_equal('Special', synIDattr(synIDtrans(synID(1, 8, 1)), 'name'))
call CheckGroup(2, 'DataOutPort', 'iclPort')
call CheckGroup(2, 'result', 'iclName')
call CheckGroup(3, "8'hA5", 'iclNumber')
call CheckGroup(4, '$WIDTH', 'iclParameter')
call CheckGroup(5, 'iWrite', 'iclString')
call CheckGroup(6, 'Module', 'iclLineComment')
call CheckGroup(6, 'TODO', 'iclTodo')
call CheckGroup(8, 'iProc', 'iclBlockComment')
call CheckGroup(9, 'ns::Leaf', 'iclTypeName')
call CheckGroup(10, 'mode', 'iclTypeName')
call setline(13, 'ActivePolarity High; LaunchEdge Rising; AccessLink a of Generic {}')
call CheckGroup(13, 'High', 'iclConstant')
call CheckGroup(13, 'Rising', 'iclConstant')
call CheckGroup(13, 'Generic', 'iclConstant')
call CheckGroup(11, 'iWrite', '')
call CheckGroup(11, '0xAA', '')
call assert_equal('// %s', &commentstring)
call assert_equal([3, 6, 0], [&shiftwidth, &tabstop, &expandtab])
let icl_comments = &comments
execute b:undo_ftplugin
call assert_equal(&g:comments, &comments)

" 6.3.2-8. A CR inside a line is lexer whitespace, including in NUMGAP.
call setline(1, ["Module\r/* type */\rDataInPort {",
      \ "  ScanRegister\rModule { ResetValue 3\r'b100; }",
      \ "  ClockPort\rClockMux { Period 10\rns; }",
      \ "  Instance\rSource\rof\rEnum;", "}"])
call CheckGroup(1, 'type', 'iclBlockComment')
call CheckGroup(1, 'DataInPort', 'iclTypeName')
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(2, "\r'b", 'iclNumber')
call CheckGroup(3, 'ClockMux', 'iclName')
call CheckGroup(3, 'ns', 'iclNumber')
call CheckGroup(4, 'Source', 'iclName')
call CheckGroup(4, 'of', 'iclTypeReference')
call CheckGroup(4, 'Enum', 'iclTypeName')

call setline(1, ['Instance u Of ::Leaf;', 'Instance x Of Generic;',
      \ 'AccessLink tap Of Generic {}', 'AccessLink al Of STD_1149_1_2001 {}'])
call CheckGroup(1, '::Leaf', 'iclTypeName')
call CheckGroup(1, 'Leaf', 'iclTypeName')
call CheckGroup(2, 'Generic', 'iclTypeName')
call CheckGroup(3, 'Generic', 'iclConstant')
call CheckGroup(4, 'STD_1149_1_2001', 'iclConstant')

call setline(1, ['Module /* first */ // second', '  /* third */ DataOutPort {',
      \ 'ScanInPort // input', '  Source;', 'Instance /* child */ u Of /* type */ ::M;',
      \ 'AccessLink /* name */ tap /* link */ Of /* protocol */ Generic {}'])
call CheckGroup(1, 'first', 'iclBlockComment')
call CheckGroup(1, 'second', 'iclLineComment')
call CheckGroup(2, 'DataOutPort', 'iclTypeName')
call CheckGroup(3, 'input', 'iclLineComment')
call CheckGroup(4, 'Source', 'iclName')
call CheckGroup(5, 'u Of', 'iclName')
call CheckGroup(5, '::M', 'iclTypeName')
call CheckGroup(6, 'Generic', 'iclConstant')

call setline(1, ['Source Source;', 'CaptureSource /* data */ Module;',
      \ "Source 1'b0;", 'ScanInSource $pin;'])
call CheckGroup(1, 'Source Source', 'iclProperty')
call CheckGroup(1, 'Source;', 'iclName')
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(3, "1'b0", 'iclNumber')
call CheckGroup(4, '$pin', 'iclParameter')

call setline(1, ['ReadCallBack M read_proc <D> <R>;', 'Attribute tag = "<D>"; // <R>'])
for token in ['<D>', 'D>', '<R>', 'R>', '>;']
  call CheckGroup(1, token, 'iclConstant')
endfor
call CheckGroup(2, '<D>', 'iclString')
call CheckGroup(2, '<R>', 'iclLineComment')

call setline(1, ['Period 10 ns;', 'Period 10 /* delay */ ps;', 'DataInPort ns;'])
call CheckGroup(1, 'ns', 'iclNumber')
call CheckGroup(2, 'ps', 'iclNumber')
call CheckGroup(2, 'delay', 'iclBlockComment')
call CheckGroup(3, 'ns', 'iclName')

call setline(1, ['LogicSignal s { a ? vec[7:0] : b; }', 'LogicSignal t { a?b:c; }',
      \ 'Instance u Of ns::Leaf;', 'Attribute tag = "a ? b : c";'])
call CheckGroup(1, '?', 'iclOperator')
call CheckGroup(1, ':0', '')
call CheckGroup(1, ': b', 'iclOperator')
call CheckGroup(2, ':c', 'iclOperator')
call CheckGroup(3, '::Leaf', 'iclTypeName')
call CheckGroup(4, '?', 'iclString')

call setline(1, ['Instance p1 of SRegP1;', 'Attribute of = 1;',
      \ 'Instance /* note */ of /* gap */ of /* type */ Generic;',
      \ 'AccessLink a of Generic {}', 'Source of;'])
call CheckGroup(1, 'p1', 'iclName')
call CheckGroup(1, 'of', 'iclTypeReference')
call CheckGroup(1, 'SRegP1', 'iclTypeName')
call CheckGroup(2, 'of', 'iclName')
call CheckGroup(3, 'of /* gap', 'iclName')
call CheckGroup(3, 'Generic', 'iclTypeName')
call CheckGroup(4, 'Generic', 'iclConstant')
call CheckGroup(5, 'of', 'iclName')

" Origen strings are single-line. IEEE based literals take precedence.
call setline(1, ["#include 'file.icl'", "Attribute label = 'hello // Module';",
      \ "Parameter x = 'hA5, 'b01; Parameter y = 4'd7;",
      \ "Attribute a = 'unfinished;", 'Module Next {}'])
call CheckGroup(1, 'file.icl', 'iclString')
call CheckGroup(2, 'hello', 'iclString')
call CheckGroup(2, 'Module', 'iclString')
call CheckGroup(3, "'hA5", 'iclNumber')
call CheckGroup(3, "'b01", 'iclNumber')
call CheckGroup(3, "4'd7", 'iclNumber')
call CheckGroup(5, 'Next', 'iclTypeName')

call setline(1, ["Attribute x = 'hA5'; Parameter y = 8'hFF;",
      \ "Attribute a = 'unfinished; Parameter p = 4'd7;"])
call CheckGroup(1, 'Parameter', 'iclDeclaration')
call CheckGroup(1, "8'hFF", 'iclNumber')
call CheckGroup(2, 'Parameter', 'iclDeclaration')
call CheckGroup(2, "4'd7", 'iclNumber')

call setline(1, ['Instance x Of :: /* pause */ Module;',
      \ 'Instance y Of ns /* note */ :: Source;'])
call CheckGroup(1, 'pause', 'iclBlockComment')
call CheckGroup(1, 'Module', 'iclTypeName')
call CheckGroup(2, 'ns /*', 'iclTypeName')
call CheckGroup(2, 'note', 'iclBlockComment')
call CheckGroup(2, 'Source', 'iclTypeName')

" IEEE 6.3.3(b). Keyword spellings remain names in signal and value positions.
call setline(1, ['Source ~ /* inverted */ Module[1];', 'CaptureSource a, // next',
      \ '  child.Source[7:0];', 'Alias A = Instance.Module;',
      \ 'LogicSignal s { Module & (Source | DataInPort); }',
      \ 'Enum E { Module = 0; Source = 1; }',
      \ 'ScanMux m SelectedBy Module { 0: Source; }',
      \ 'InputPort Module = Source;', 'Chain Module { Port Source; }',
      \ 'ReadCallBack ::Module::Source Instance <D>;',
      \ 'LogicSignal f { a ? Source[1:0] : Module; }',
      \ 'AccessLink tap Of STD_1149_1_2013 { BSDLEntity Module;',
      \ '  TEST { ScanInterface { Source; } ActiveSignals { Module; } } }',
      \ 'DataOutPort d { Enable Module; Source a, ~Source; }'])
for [n, name] in [[1, 'Module'], [3, 'Source'], [4, 'Instance'], [4, 'Module'],
      \ [5, 'Module'], [5, 'Source'], [5, 'DataInPort'], [6, 'Module'], [6, 'Source'],
      \ [7, 'Module'], [7, 'Source'], [8, 'Module'], [8, 'Source'], [9, 'Module'],
      \ [9, 'Source'], [10, 'Instance'], [11, 'Source'], [11, 'Module'],
      \ [12, 'Module'], [13, 'Source'], [13, 'Module'], [14, 'Module'], [14, 'Source;']]
  call CheckGroup(n, name, 'iclName')
endfor
call CheckGroup(1, 'inverted', 'iclBlockComment')
call CheckGroup(2, 'next', 'iclLineComment')
call CheckGroup(3, '7', 'iclNumber')
call CheckGroup(10, 'Module', 'iclTypeName')
call CheckGroup(10, '<D>', 'iclConstant')
call CheckGroup(11, ':0', '')
call CheckGroup(11, ': Module', 'iclOperator')
call CheckGroup(14, 'Source a', 'iclProperty')

call setline(1, ['LogicSignal s[0] { Module; }', 'ScanInterface /* gap */ Module { Port Source; }',
      \ 'LogicSignal incomplete { a & b;', 'Module Recovered { DataInPort x; }'])
call CheckGroup(1, 'Module', 'iclName')
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(4, 'Module', 'iclTypeKeyword')
call CheckGroup(4, 'DataInPort', 'iclPort')

" IEEE 6.4.17, R05-generic-opaque. Only standard TAP bodies contain ICL.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/generic.icl')
call setline(1, ['AccessLink a Of Generic /* before */ {',
      \ '  Module Foo { "escaped \" }" /* } */ Source $x; }',
      \ '  // { ignored', '  Attribute ignored;', '}',
      \ 'AccessLink b Of Custom { ActiveSignals { mode[$missing]; } }',
      \ 'AccessLink c Of STD_1149_1_2001 { BSDLEntity Chip;',
      \ '  READ { ActiveSignals { x; } } }', 'DataInPort after;'])
call CheckGroup(1, 'Generic', 'iclConstant')
call CheckGroup(1, 'before', 'iclBlockComment')
call CheckGroup(2, 'Module', '')
call CheckGroup(2, 'escaped', 'iclString')
call CheckGroup(2, '/*', 'iclBlockComment')
call CheckGroup(2, 'Source', '')
call CheckGroup(2, '$x', '')
call CheckGroup(3, 'ignored', 'iclLineComment')
call CheckGroup(4, 'Attribute', '')
call CheckGroup(6, 'Custom', 'iclTypeName')
call CheckGroup(6, 'ActiveSignals', '')
call CheckGroup(6, '$missing', '')
call CheckGroup(7, 'BSDLEntity', 'iclProperty')
call CheckGroup(8, 'READ', 'iclName')
call CheckGroup(8, 'ActiveSignals', 'iclProperty')
call CheckGroup(9, 'DataInPort', 'iclPort')

" Generic controller text treats single quotes as ordinary characters.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/opaque-quotes.icl')
call setline(1, ["AccessLink a Of Generic { ' } Attribute a; AccessLink b Of Generic { ' }",
      \ "AccessLink c Of Custom { ' } Parameter Width = 4; AccessLink d Of Custom { ' }",
      \ 'AccessLink e Of Custom { "}" '' /* } */ } DataInPort after;',
      \ "Attribute label = 'Origen string';"])
call CheckGroup(1, 'Attribute', 'iclDeclaration')
call CheckGroup(1, 'AccessLink b', 'iclDeclaration')
call CheckGroup(2, 'Parameter', 'iclDeclaration')
call CheckGroup(2, 'Width', 'iclName')
call CheckGroup(3, '"}"', 'iclString')
call CheckGroup(3, '/*', 'iclBlockComment')
call CheckGroup(3, 'DataInPort', 'iclPort')
call CheckGroup(4, 'Origen', 'iclString')

" Published LiU forms. IEEE keyword spellings are also ICL identifiers.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/published.icl')
call setline(1, ['PortGroup /*kw*/ Source /*name*/ { Module[1:0], Instance, AccessLink }',
      \ 'PortGroup tap_side {si, so, en}', 'Module PortGroup { Attribute PortGroup; }',
      \ 'ScanMux mux1 sr { 0: si; }', 'ScanMux /*a*/ mux2[0] /*b*/',
      \ '  sel /*c*/ { 1: so; }', 'ScanMux mux3 SelectedBy Module { 0: Source; }',
      \ 'AllowBroadcastOnScanInterface A, /* next */ Module, B;'])
call CheckGroup(1, 'Module', 'iclName')
call CheckGroup(1, 'Instance', 'iclName')
call CheckGroup(1, 'AccessLink', 'iclName')
call CheckGroup(2, 'si,', 'iclName')
call CheckGroup(3, 'PortGroup', 'iclTypeName')
call CheckGroup(4, 'sr', 'iclName')
call CheckGroup(5, 'mux2', 'iclName')
call CheckGroup(6, 'sel', 'iclName')
call CheckGroup(7, 'SelectedBy', 'iclProperty')
call CheckGroup(7, 'Module', 'iclName')
call CheckGroup(7, 'Source', 'iclName')
call CheckGroup(8, 'A,', 'iclName')
call CheckGroup(8, 'Module', 'iclName')
call CheckGroup(8, 'B;', 'iclName')

" LiU PortGroup members may be separated by whitespace alone.
call setline(1, ['PortGroup P {', '  Module Port ScanInPort', '  Source Alias[1:0] // names',
      \ '  ScanInterface /* gap */ AccessLink', '}', 'DataInPort next;'])
call CheckGroup(1, 'PortGroup', 'iclDeclaration')
for [n, word] in [[2, 'Module'], [2, 'Port'], [2, 'ScanInPort'], [3, 'Source'],
      \ [3, 'Alias'], [4, 'ScanInterface'], [4, 'AccessLink']]
  call CheckGroup(n, word, 'iclName')
endfor
call CheckGroup(3, '1:0', 'iclNumber')
call CheckGroup(4, '/*', 'iclBlockComment')
call CheckGroup(6, 'DataInPort', 'iclPort')

" A missing legacy body must not absorb the next declaration.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/missing-body.icl')
call setline(1, ['ScanMux m[0]', 'DataInPort a;', 'ScanMux m',
      \ 'Module Next { DataInPort y; }', 'PortGroup P {', 'DataInPort b;'])
call CheckGroup(1, 'ScanMux', 'iclDeclaration')
call CheckGroup(2, 'DataInPort', 'iclPort')
call CheckGroup(2, 'a;', 'iclName')
call CheckGroup(4, 'Module', 'iclTypeKeyword')
call CheckGroup(4, 'Next', 'iclTypeName')
call CheckGroup(6, 'DataInPort', 'iclPort')
call CheckGroup(6, 'b;', 'iclName')

call setline(1, ['PortGroup P {', 'Instance u Of Target;', 'Enum E {',
      \ 'ScanMux m SelectedBy k { 0 : a; }', 'PortGroup Q {',
      \ '  Module Source Of // still names;', '  Port Instance /* ; */ ScanMux', '}'])
call CheckGroup(1, 'PortGroup', 'iclDeclaration')
call CheckGroup(2, 'Instance', 'iclDeclaration')
call CheckGroup(2, 'Target', 'iclTypeName')
call CheckGroup(4, 'ScanMux', 'iclDeclaration')
call CheckGroup(4, 'SelectedBy', 'iclProperty')
call CheckGroup(6, 'Module', 'iclName')
call CheckGroup(6, 'Of', 'iclName')
call CheckGroup(7, 'ScanMux', 'iclName')

call setline(1, ['PortGroup P {', 'Module Foo', '{ DataInPort x; }'])
call CheckGroup(1, 'PortGroup', 'iclDeclaration')
call CheckGroup(2, 'Module', 'iclTypeKeyword')
call CheckGroup(2, 'Foo', 'iclTypeName')
call CheckGroup(3, 'DataInPort', 'iclPort')

" Recover a complete final module only if the controller has no closing brace.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/unfinished-link.icl')
call setline(1, ['Module First {', '  AccessLink a Of Generic {', '    raw { x }',
      \ 'Module Next {', '  DataInPort pin;', '  DataOutPort q { Source pin; }', '}'])
call CheckGroup(4, 'Module', 'iclTypeKeyword')
call CheckGroup(4, 'Next', 'iclTypeName')
call CheckGroup(5, 'DataInPort', 'iclPort')
call CheckGroup(6, 'Source', 'iclProperty')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/controller-text.icl')
call setline(1, ['Module Top {', '  AccessLink link Of Custom {',
      \ 'Module Fake { DataInPort hidden; }', '  }', '  DataInPort visible;', '}'])
call CheckGroup(3, 'Module', '')
call CheckGroup(3, 'DataInPort', '')
call CheckGroup(5, 'DataInPort', 'iclPort')

" In R05-keyword the instruction itself is called ScanInterface.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/accesslink.icl')
call setline(1, ['AccessLink tap Of STD_1149_1_2013 {', '  BSDLEntity Chip;',
      \ '  ScanInterface { ActiveSignals { BSDLEntity; ActiveSignals; ScanInterface; } }',
      \ '  /* next */ Module { ScanInterface { child.Source; } }', '}',
      \ 'Module M { /* multi', ' // comment', ' */ DataInPort d; }'])
call CheckGroup(3, 'ScanInterface {', 'iclName')
call CheckGroup(3, 'ActiveSignals {', 'iclProperty')
call CheckGroup(3, 'ActiveSignals;', 'iclName')
call CheckGroup(4, 'Module', 'iclName')
call CheckGroup(4, 'ScanInterface', 'iclDeclaration')
call CheckGroup(4, 'Source', 'iclName')
call CheckGroup(6, 'Module', 'iclTypeKeyword')
call CheckGroup(8, 'DataInPort', 'iclPort')

" Unfinished AccessLink instructions must not consume a later module.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/unfinished.icl')
call setline(1, ['AccessLink tap Of STD_1149_1_2013 { BSDLEntity Chip;',
      \ '  Module { ActiveSignals { Source; } }',
      \ '  TEST { ActiveSignals { Module; }',
      \ 'Module Next { DataInPort d; }', 'Module More { ScanInPort si; }'])
call CheckGroup(2, 'Module', 'iclName')
call CheckGroup(3, 'ActiveSignals', 'iclProperty')
call CheckGroup(4, 'Module', 'iclTypeKeyword')
call CheckGroup(4, 'Next', 'iclTypeName')
call CheckGroup(4, 'DataInPort', 'iclPort')
call CheckGroup(5, 'Module', 'iclTypeKeyword')

" Jump into an enum before any of its earlier members have been drawn.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/enum-jump.icl')
call setline(1, ['Enum State {'] + map(range(1, 80), '"  V" . v:val . " = " . v:val . ";"')
      \ + ['  Module = 88;', 'Source = 99;', '}'])
call CheckGroup(82, 'Module', 'iclName')
call CheckGroup(83, 'Source', 'iclName')

" A cold jump beyond the sync window can still identify enum assignments.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-enum.icl')
call setline(1, ['Enum Big {'] + map(range(1, 200), '"V" . v:val . " = " . v:val . ";"')
      \ + ['// following member', 'Module /* gap */ = 201;', 'Source = 202;', '}',
      \ 'Module Next { DataInPort d; }'])
call CheckGroup(203, 'Module', 'iclName')
call CheckGroup(203, 'gap', 'iclBlockComment')
call CheckGroup(204, 'Source', 'iclName')
call CheckGroup(206, 'Module', 'iclTypeKeyword')
call CheckGroup(206, 'DataInPort', 'iclPort')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/numbers.icl')
" Numbers may span lexer NUMGAP whitespace/comments, which retain their groups.
call setline(1, ["Module M { Parameter P = 'h", 'A5;',
      \ "Parameter Q = 'h /* comment */ A5;",
      \ "Parameter R = $WIDTH /* width */ 'B // digits", '10_x;',
      \ "Parameter S = 8", "/* width */ 'D /* digits", '*/ 12_3;',
      \ "Parameter T = 'H /* stars **/ FF; Parameter after = 1;",
      \ 'ToClockPort c { Period 10ns; }',
      \ 'Attribute text = "8''h /* text */ A5 10ns";',
      \ "Parameter bad = 'h;", 'A5; Parameter following = 2;',
      \ "Parameter bad = 'b /* no digits */ ;", 'FACE;',
      \ "Parameter bad = 'h /* closed */ ; /* separate */ FACE;",
      \ 'Module Next {}', '}'])
call CheckGroup(1, "'h", 'iclNumber')
call CheckGroup(2, 'A5', 'iclNumber')
call CheckGroup(3, "'h", 'iclNumber')
call CheckGroup(3, 'comment', 'iclBlockComment')
call CheckGroup(3, 'A5', 'iclNumber')
call CheckGroup(4, '$WIDTH', 'iclNumber')
call CheckGroup(4, 'width', 'iclBlockComment')
call CheckGroup(4, "'B", 'iclNumber')
call CheckGroup(4, 'digits', 'iclLineComment')
call CheckGroup(5, '10_x', 'iclNumber')
call CheckGroup(6, '8', 'iclNumber')
call CheckGroup(7, 'width', 'iclBlockComment')
call CheckGroup(7, "'D", 'iclNumber')
call CheckGroup(7, 'digits', 'iclBlockComment')
call CheckGroup(8, '*/', 'iclBlockComment')
call CheckGroup(8, '12_3', 'iclNumber')
call CheckGroup(9, 'stars', 'iclBlockComment')
call CheckGroup(9, 'FF', 'iclNumber')
call CheckGroup(9, 'after', 'iclName')
call CheckGroup(10, '10ns', 'iclNumber')
call CheckGroup(10, 'ns', 'iclNumber')
call CheckGroup(11, 'A5', 'iclString')
call CheckGroup(11, '10ns', 'iclString')
call CheckGroup(13, 'A5', '')
call CheckGroup(13, 'following', 'iclName')
call CheckGroup(14, 'no digits', 'iclBlockComment')
call CheckGroup(15, 'FACE', '')
call CheckGroup(16, 'FACE', '')
call CheckGroup(17, 'Module', 'iclTypeKeyword')
for unit in ['as', 'fs', 'ps', 'ns', 'us', 'ms', 's']
  call setline(19, 'ToClockPort c { Period 1_000' . unit . '; }')
  call CheckGroup(19, '1_000' . unit, 'iclNumber')
  call CheckGroup(19, unit . ';', 'iclNumber')
endfor
call setline(19, ["Parameter P = 'h /* stars ***", '*/ A5;'])
call CheckGroup(19, "'h", 'iclNumber')
call CheckGroup(19, 'stars', 'iclBlockComment')
call CheckGroup(20, 'A5', 'iclNumber')
call setline(19, ['Parameter bad = 10nseconds;',
      \ "Parameter bad = 'h /* unterminated", 'A5;'])
call CheckGroup(19, '10nseconds', '')
call CheckGroup(21, 'A5', 'iclBlockComment')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/example.pdl')
call assert_equal('pdl', &filetype)
call assert_equal('pdl', get(b:, 'current_syntax', ''))
call setline(1, ['iPDLLevel 1 -version STD_1687_2014',
      \ 'iProcsForModule Demo',
      \ 'iProc run {value} {',
      \ '  iWrite reg[7:0] 0xAX',
      \ '  iRead reg 0b1x',
      \ '  if {$value} { iCall child.ns::helper }',
      \ '  set status "value=[iGetStatus]"',
      \ '  iNote "iWrite Module 0xAA"',
      \ '  # iWrite Module TODO',
      \ '  set text value#not_comment',
      \ '  Module Foo',
      \ '}'])
call CheckGroup(1, 'iPDLLevel', 'pdlCommand')
call CheckGroup(1, '-version', 'pdlOption')
call CheckGroup(1, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(3, 'run', 'pdlProcedure')
call CheckGroup(4, 'iWrite', 'pdlCommand')
call CheckGroup(4, '0xAX', 'pdlNumber')
call CheckGroup(5, '0b1x', 'pdlNumber')
call CheckGroup(6, 'if', 'tclConditional')
call CheckGroup(6, '$value', 'tclVarRef')
call CheckGroup(6, 'child.ns::helper', 'pdlProcedure')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(8, 'iWrite', 'tclString')
call CheckGroup(9, 'iWrite', 'tclComment')
call assert_notequal('tclComment', synIDattr(synID(10, stridx(getline(10), '#') + 1, 1), 'name'))
call CheckGroup(11, 'Module', '')
call setline(13, 'iState reg 0xAA -LastReadValue; iSetFail "bad" -quit')
call CheckGroup(13, '-LastReadValue', 'pdlOption')
call CheckGroup(13, '-quit', 'pdlOption')
call setline(14, ['iGetReadData reg -hex',
      \ 'set data "[iGetReadData reg -hex]"',
      \ 'iNote "iGetReadData reg -hex"'])
call CheckGroup(14, '-hex', 'pdlOption')
call CheckGroup(15, '-hex', 'pdlOption')
call CheckGroup(16, '-hex', 'tclString')
" IEEE 1687-2014 7.9.21: tags are options, but quoted note text is data.
call setline(17, ['iNote -comment "test conditions should be stable now"',
      \ 'iNote -status "INFO: PLLs started"',
      \ 'set note "[iNote -status "ready"]"',
      \ 'iNote -comment "-status is literal text"'])
call CheckGroup(17, '-comment', 'pdlOption')
call CheckGroup(18, '-status', 'pdlOption')
call CheckGroup(19, '-status', 'pdlOption')
call CheckGroup(20, '-status', 'tclString')
call setline(21, ['iScan tap 8 -skip_model_state_simulation',
      \ 'iNote "-skip_model_state_simulation"',
      \ '# -skip_model_state_simulation'])
call CheckGroup(21, '-skip_model_state_simulation', 'pdlOption')
call CheckGroup(22, '-skip_model_state_simulation', 'tclString')
call CheckGroup(23, '-skip_model_state_simulation', 'tclComment')
call assert_equal('# %s', &commentstring)
call assert_equal([3, 6, 0], [&shiftwidth, &tabstop, &expandtab])

for unit in ['as', 'fs', 'ps', 'ns', 'us', 'ms', 's']
  call setline(1, 'iRunLoop -time 1.0' . unit . ';')
  call CheckGroup(1, '1.0', 'pdlNumber')
  call CheckGroup(1, 's;', 'pdlNumber')
endfor
call setline(1, ['iRunLoop -time 1.0e-3s', 'iRunLoop -time 400ns',
      \ 'iNote "1.0ms"', '# 400ns', 'iRunLoop -time 12nsuffix'])
call CheckGroup(1, 'e-3s', 'pdlNumber')
call CheckGroup(2, 'ns', 'pdlNumber')
call CheckGroup(3, '1.0ms', 'tclString')
call CheckGroup(4, '400ns', 'tclComment')
call CheckGroup(5, 'nsuffix', '')

" Tessent iClockOverride accepts the period and unit as separate words.
for unit in ['as', 'fs', 'ps', 'ns', 'us', 'ms', 's']
  call setline(1, 'iClockOverride ck -period 20 ' . unit . '; iApply')
  call CheckGroup(1, unit . ';', 'pdlPeriodUnit')
  call CheckGroup(1, '20', 'tclNumber')
  call CheckGroup(1, 'iApply', 'pdlCommand')
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/split-period.pdl')
call setline(1, ['iClockOverride ck -period 1.25e-2 ps', 'iClockOverride ck {-period} {20} {ns}',
      \ 'iClockOverride ck "-period" $count us', 'iClockOverride ck -period 20 \', '  fs',
      \ 'iClockOverride ck {*}[list -period 20 ms]', 'iClockOverride ck {*}{-period} 1.5 ns',
      \ 'iClockOverride ck -period {*}[::list 10 ns]', 'iClockOverride ck -period 10 ns-other',
      \ 'iClockOverride ck -period 2 "ns"', 'iRunLoop -time 10 ns', 'iNote {20 ns}',
      \ 'set val [list -period 10 ns]', 'iRead ns 0b1', 'iClockOverride ck -period 10ns'])
call CheckGroup(1, 'iClockOverride', 'pdlCommand')
call CheckGroup(2, 'iClockOverride', 'pdlCommand')
for [n, u] in [[1, 'ps'], [2, 'ns'], [3, 'us'], [5, 'fs'], [6, 'ms'], [7, 'ns'], [8, 'ns']]
  call CheckGroup(n, u, 'pdlPeriodUnit')
endfor
call CheckGroup(3, '$count', 'tclVarRef')
call CheckGroup(4, '\', 'tclLineContinue')
call CheckGroup(6, 'iClockOverride', 'pdlCommand')
call CheckGroup(10, 'ns', 'tclString')
for n in [9, 11, 12, 13, 14]
  call CheckGroup(n, 'ns', '')
endfor
call CheckGroup(15, 'ns', 'pdlNumber')

" Tessent iWrite mode words are constants only as option values.
let ignore = '-ignore_when_value_already_present'
for mode in ['auto', 'off', 'on']
  call setline(1, ['iWrite reg 0b1 ' . ignore . ' ' . mode . '; iApply',
        \ 'iWrite reg 1 {' . ignore . '} {' . mode . '}',
        \ 'iWrite reg 1 "' . ignore . '" ' . mode,
        \ 'iWrite reg 1 {*}[list ' . ignore . '] ' . mode,
        \ 'iWrite reg 1 ' . ignore . ' {*}[::list ' . mode . ']',
        \ 'iWrite reg 1 ' . ignore . ' "' . mode . '"',
        \ 'iWrite reg 1 ' . ignore . ' ' . mode . '-suffix',
        \ 'iWrite ' . mode . ' 1', 'iNote {' . mode . '}', 'set policy ' . mode])
  call CheckGroup(1, ignore, 'pdlOption')
  for n in range(1, 5)
    call CheckGroup(n, mode, 'pdlWriteMode')
  endfor
  call CheckGroup(1, 'iApply', 'pdlCommand')
  call CheckGroup(6, mode, 'tclString')
  call CheckGroup(10, mode, mode ==# 'auto' ? '' : 'tclBoolean')
  for n in range(7, 9)
    call CheckGroup(n, mode, '')
  endfor
endfor
call setline(1, ['iWrite reg 1 ' . ignore . ' \', '  auto', 'iWrite reg 1 ' . ignore . ' $policy'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, 'auto', 'pdlWriteMode')
call CheckGroup(3, '$policy', 'tclVarRef')
unlet ignore

" Tessent -after takes a state transition or a list of transitions.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tap-states.pdl')
call setline(1, ['iForcePort GPIO[3] 0b1 -after DRSHIFT:DREXIT1; iApply',
      \ 'iComparePort GPIO 0b0 -after {DRSELECT:DRCAPTURE IRSHIFT:IREXIT1}',
      \ 'iForcePort pin -release -after {DREXIT1:DRUPDATE', ' DRUPDATE:IDLE}',
      \ 'iComparePort p 0b0 {-after} {RESET:IDLE}',
      \ 'iForcePort pin 0b1 {*}[list -after DRPAUSE:DREXIT2]',
      \ 'iComparePort pin 0b0 -after "DRSHIFT:DREXIT1"',
      \ 'iForcePort pin 1 -after DRSHIFT:DREXIT1-suffix', 'iRead DRSHIFT',
      \ 'iNote {DRSHIFT:DREXIT1}', 'set state IDLE', 'iGoToTapState DRPAUSE',
      \ 'iGoToTapState IDLE; iApply', 'iGoToTapState IRPAUSE',
      \ 'iGoToTapState $target', 'iGoToTapState IDLE-suffix', 'iApply'])
for [n, state] in [[1, 'DRSHIFT'], [1, 'DREXIT1'], [2, 'DRSELECT'], [2, 'DRCAPTURE'],
      \ [2, 'IRSHIFT'], [2, 'IREXIT1'], [3, 'DRUPDATE'], [4, 'IDLE'], [5, 'RESET'],
      \ [6, 'DREXIT2'], [12, 'DRPAUSE'], [13, 'IDLE'], [14, 'IRPAUSE']]
  call CheckGroup(n, state, 'pdlTapState')
endfor
call CheckGroup(1, '-after', 'pdlOption')
call CheckGroup(7, 'DRSHIFT', 'tclString')
for n in [8, 9, 10]
  call CheckGroup(n, 'DRSHIFT', '')
endfor
call CheckGroup(11, 'IDLE', '')
call CheckGroup(15, '$target', 'tclVarRef')
call CheckGroup(16, 'IDLE', '')
for n in [1, 13, 17]
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor

call setline(1, ['iClockOverride ck {*}[list -period] "20ns"; iApply',
      \ 'iClockOverride ck -period {*}[list "20ns"]; iApply',
      \ 'iClockOverride ck {*}{-period} "20 $unit"; iApply',
      \ 'iClockOverride ck -period {*}[::list "20 $unit"]; iApply',
      \ 'iClockOverride ck {*}{-period} "20" ns; iApply',
      \ 'iClockOverride ck -period {*}[list "20" ns]; iApply',
      \ 'iClockOverride ck -period {*}[list "20 ns"]; iApply', 'iReset'])
call CheckGroup(8, 'iReset', 'pdlCommand')
for n in range(1, 7)
  call CheckGroup(n, '20', 'tclString')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
for n in [3, 4]
  call CheckGroup(n, '$unit', 'tclVarRef')
endfor
for n in [5, 6]
  call CheckGroup(n, 'ns', 'pdlPeriodUnit')
endfor

" IEEE 7.5.3 and 7.7–8. A hex-shaped suffix can be part of a scalar.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/hex-names.pdl')
call setline(1, ['iWrite u0xAA.reg0xBB[7:0] 0x12; iApply', 'iRead sensor0Xff',
      \ 'iWrite reg0x11 VALUE0xAB', 'iWrite dev0x1.sel0x2(0x3:0) 0b10',
      \ 'iScan tap0xA 8 -si 0xAC', 'iGetReadData bank0xF -hex',
      \ 'iWrite {u0xCC.reg0x12} 0xA0xF', 'iWrite {*}[list reg0xCA 0xFF]',
      \ 'iProc f0xAB {arg0xDE {x MODE0xB}} {iRead r0xE}',
      \ 'iCall f0xAB r0xF', 'iWrite $reg0xFF 0x2', 'iNote "text0x00"',
      \ 'iRead block0x10.reg[0x7:0b0] 0Xff', 'iWrite reg0x0 0x00 -ignore_when_value_already_present on'])
for [n, suffix] in [[1, '0xAA'], [1, '0xBB'], [2, '0Xff'], [3, '0x11'], [3, '0xAB'],
      \ [4, '0x1'], [4, '0x2'], [5, '0xA'], [6, '0xF'], [7, '0xCC'], [7, '0x12'],
      \ [8, '0xCA'], [9, '0xDE'], [9, '0xB'], [9, '0xE'], [10, '0xF'], [13, '0x10'], [14, '0x0 ']]
  call CheckGroup(n, suffix, '')
endfor
for [n, word] in [[1, '7:0'], [1, '0x12'], [4, '0x3'], [5, '0xAC'], [8, '0xFF'],
      \ [11, '0x2'], [13, '0x7'], [13, '0Xff'], [14, '0x00']]
  call CheckGroup(n, word, 'tclNumber')
endfor
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(4, '0b10', 'pdlNumber')
call CheckGroup(6, '-hex', 'pdlOption')
call CheckGroup(7, '0xA0xF', 'pdlNumber')
call CheckGroup(9, '0xAB', 'pdlProcedure')
call CheckGroup(10, '0xAB', 'pdlProcedure')
call CheckGroup(11, '0xFF', 'tclVarRef')
call CheckGroup(12, '0x00', 'tclString')
call CheckGroup(13, '0b0', 'pdlNumber')
call CheckGroup(14, 'on', 'pdlWriteMode')

" 7.9.3. The version spelling can also be a register or an enum name.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/version-names.pdl')
call setline(1, ['iRead STD_1687_2014', 'iWrite u.STD_1687_2014 0xFF',
      \ 'iWrite reg STD_1687_2014', 'iScan STD_1687_2014 4 -si 0xF',
      \ 'iNote -comment STD_1687_2014', 'iCall f STD_1687_2014',
      \ 'iWrite {*}[list STD_1687_2014 1]', 'iCall STD_1687_2014 0b1',
      \ 'iPDLLevel 1 {*}[list -version] STD_1687_2014; iApply',
      \ 'iPDLLevel 1 "-version" {*}[::list STD_1687_2014]',
      \ 'iPDLLevel {*}{1 -version} {*}{STD_1687_2014}',
      \ 'iPDLLevel 1 -version STD_1687_2014-extra', 'iApply'])
for n in range(1, 7)
  call CheckGroup(n, 'STD_1687_2014', '')
endfor
call CheckGroup(8, 'STD_1687_2014', 'pdlProcedure')
for n in [9, 10, 11]
  call CheckGroup(n, 'STD_1687_2014', 'pdlConstant')
endfor
call CheckGroup(9, 'iApply', 'pdlCommand')
call CheckGroup(12, 'STD_1687_2014', '')
call CheckGroup(13, 'iApply', 'pdlCommand')

" Tcl strings need the space before an indented quote on a continued line.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/continued-quote.pdl')
call setline(1, ['iPDLLevel 1 -version \', '  "STD_1687_2014"; iApply', 'iRead x',
      \ 'iNote -comment \', '  "note $arg [iGetStatus -clear]"; iApply',
      \ 'iWrite reg \', '  "hello"; iApply', 'iRunLoop -time \', '  "1.0ns"; iApply',
      \ 'iScan tap 4 -si \', '  "0b11 $bits"; iApply', 'iRead next'])
for [n, word] in [[2, 'STD_1687_2014'], [5, 'note'], [7, 'hello'], [9, '1.0ns'], [11, '0b11']]
  call CheckGroup(n - 1, '\', 'tclLineContinue')
  call CheckGroup(n, word, 'tclString')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call CheckGroup(3, 'iRead', 'pdlCommand')
call CheckGroup(5, '$arg', 'tclVarRef')
call CheckGroup(5, 'iGetStatus', 'pdlCommand')
call CheckGroup(5, '-clear', 'pdlOption')
call CheckGroup(11, '$bits', 'tclVarRef')
call CheckGroup(12, 'iRead', 'pdlCommand')

" The last word in an expanded command prefix can select the next value.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/expanded-prefix.pdl')
call setline(1, ['{*}[list iPDLLevel 1 -version] STD_1687_2014; iApply',
      \ '{*}{iPDLLevel 1 -version} {STD_1687_2014}',
      \ '{*}"iPDLLevel 1 -version" STD_1687_2014',
      \ 'iPDLLevel 1 -version {*}[list \', '  STD_1687_2014]; iApply',
      \ '{*}[list iScan tap 4 -si] "0b11 00" -so {0b10 01}; iApply',
      \ '{*}[list iRunLoop -time] {1.0ns}; iApply',
      \ 'iCall f {text -version} STD_1687_2014'])
for n in [1, 2, 3, 5]
  call CheckGroup(n, 'STD_1687_2014', 'pdlConstant')
endfor
for n in [1, 5, 6, 7]
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call CheckGroup(4, '\', 'tclLineContinue')
call CheckGroup(6, '0b11', 'pdlNumber')
call CheckGroup(6, '-so', 'pdlOption')
call CheckGroup(6, '0b10', 'pdlNumber')
call CheckGroup(7, '1.0ns', 'pdlNumber')
call CheckGroup(8, 'STD_1687_2014', '')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/expanded-close.pdl')
call setline(1, ['iPDLLevel 1 {*}[list -version \', '  ] STD_1687_2014; iApply',
      \ 'iPDLLevel 1 {*}{-version \', '  } STD_1687_2014; iApply',
      \ 'iPDLLevel 1 {*}[list -version \', '  ] {*}[list STD_1687_2014]; iApply',
      \ '{*}"iPDLLevel 1 -version" {*}[list STD_1687_2014]; iApply'])
for n in [2, 4, 6, 7]
  call CheckGroup(n, 'STD_1687_2014', 'pdlConstant')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor

" 7.9.3, 7.9.17 and Tessent. Braces can wrap one literal argument.
call setline(1, ['iPDLLevel 1 -version {STD_1687_2014}',
      \ 'iPDLLevel {*}{{1} {-version} {STD_1687_2014}}',
      \ 'iRunLoop -time {1.0e-3s}', 'iClockOverride ck -period {400ns}',
      \ 'iRunLoop {*}[list -time {2.0ps}]', 'iNote {wait 2.0ps}',
      \ 'iNote {see STD_1687_2014}', 'set t {400ns}', 'iRunLoop -time {2.0psuffix}',
      \ 'iNote -comment {STD_1687_2014}', 'iNote {400ns}',
      \ 'iRunLoop {-time} {4.0ms}', 'iClockOverride clk -period {3.0ns}'])
for n in [1, 2]
  call CheckGroup(n, 'STD_1687_2014', 'pdlConstant')
endfor
call CheckGroup(3, 'e-3s', 'pdlNumber')
call CheckGroup(4, 'ns', 'pdlNumber')
call CheckGroup(5, 'ps', 'pdlNumber')
call CheckGroup(6, 'ps', '')
call CheckGroup(7, 'STD_1687_2014', '')
call CheckGroup(8, 'ns', '')
call CheckGroup(9, 'psuffix', '')
call CheckGroup(10, 'STD_1687_2014', '')
call CheckGroup(11, 'ns', '')
call CheckGroup(12, 'ms', 'pdlNumber')
call CheckGroup(13, 'ns', 'pdlNumber')

call setline(1, ['iRunLoop -time \', '  {3.0ns}', 'iPDLLevel 1 -version \', '  {STD_1687_2014}'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, 'ns', 'pdlNumber')
call CheckGroup(3, '\', 'tclLineContinue')
call CheckGroup(4, 'STD_1687_2014', 'pdlConstant')

" Level 1. A literal quoted switch still introduces a typed PDL argument.
call setline(1, ['iScan tap 4 "-si" {0b10 10} "-so" "0b01 11"',
      \ 'iPDLLevel 1 "-version" {STD_1687_2014}',
      \ 'iRunLoop "-time" {1.0e-3s}', 'iClockOverride ck "-period" {400ns}',
      \ 'iScan tap 4 {*}[list "-si" {0b11 00}]',
      \ 'iScan tap 4 {*}{"-so" {0b00 01}}', 'iScan tap 4 "-si" \', '  "0b10 01"',
      \ 'iScan tap 4 "-si" "0b11 $bits"; iApply',
      \ 'iScan tap 4 "-si$mode" "0b11 00"', 'iNote -comment "-si"; iRead pin',
      \ 'iRunLoop "-time" {2.0nsuffix}', 'iApply'])
for [n, word] in [[1, '-si'], [1, '-so'], [2, '-version'], [3, '-time'], [4, '-period'],
      \ [5, '-si'], [6, '-so'], [7, '-si'], [9, '0b11'], [10, '00'], [11, '-si']]
  call CheckGroup(n, word, 'tclString')
endfor
for [n, word] in [[1, '10}'], [1, '11"'], [3, 'e-3s'], [4, 'ns'], [5, '00}'],
      \ [6, '01}'], [8, '01"']]
  call CheckGroup(n, word, 'pdlNumber')
endfor
call CheckGroup(2, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(7, '\', 'tclLineContinue')
call CheckGroup(9, '$bits', 'tclVarRef')
call CheckGroup(9, 'iApply', 'pdlCommand')
call CheckGroup(10, '$mode', 'tclVarRef')
call CheckGroup(11, 'iRead', 'pdlCommand')
call CheckGroup(12, 'nsuffix', '')
call CheckGroup(13, 'iApply', 'pdlCommand')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/continued-switch.pdl')
call setline(1, ['iScan tap 4 \', '"-si" {0b11 00}', 'iScan tap 4 "-si.bad" "0b11 00"',
      \ 'set words [list "-si" "0b01 10"]', 'iNote "-time {1.0ns}"; iApply'])
call CheckGroup(2, '-si', 'tclString')
call CheckGroup(2, '00', 'pdlNumber')
call CheckGroup(3, '00', 'tclString')
call CheckGroup(4, '10', 'tclString')
call CheckGroup(5, 'ns', 'tclString')
call CheckGroup(5, 'iApply', 'pdlCommand')

" K04 and T11. An option and its argument can straddle an expansion.
call setline(1, ['iScan tap 4 {*}{-si} {0b00 11} -stable; iApply',
      \ 'iScan tap 4 {*}[list "-so"] "0b11 00"', 'iRunLoop {*}[list "-time"] {400ns}',
      \ 'iPDLLevel {*}{1 -version} {STD_1687_2014}',
      \ 'iClockOverride clk {*}{{-period}} {1.0ns}',
      \ 'iScan tap 4 -si {*}{{0b00 11}} -so 0b1100',
      \ 'iScan tap 4 "-so" {*}[list "0b10 01" -stable]; iApply',
      \ 'iRunLoop -time {*}[list {1.0ns}]', 'iPDLLevel 1 -version {*}{{STD_1687_2014}}',
      \ 'iScan tap 4 {*}{-si.bad} "0b11 00"', 'set x [list "-si" {0b11 00}]',
      \ 'iScan tap 4 {*}{-si} "0b01 $bits"; iApply'])
for [n, word] in [[1, '11}'], [2, '00"'], [3, 'ns'], [5, 'ns'], [6, '11}'], [7, '01"'], [8, 'ns']]
  call CheckGroup(n, word, 'pdlNumber')
endfor
for n in [4, 9]
  call CheckGroup(n, 'STD_1687_2014', 'pdlConstant')
endfor
for n in [1, 7]
  call CheckGroup(n, '-stable', 'pdlOption')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call CheckGroup(2, '-so', 'tclString')
call CheckGroup(6, '{*}', 'tclExpand')
call CheckGroup(6, '-so', 'pdlOption')
call CheckGroup(7, 'list', 'tclCommand')
call CheckGroup(10, '00', 'tclString')
call CheckGroup(11, '00', 'tclNumber')
call CheckGroup(12, '$bits', 'tclVarRef')
call CheckGroup(12, 'iApply', 'pdlCommand')

call setline(1, ['iScan tap 4 {*}{-si} {*}{{0b11 00}} -stable',
      \ 'iRunLoop {*}[list "-time"] {*}[list {1.0ns}]',
      \ 'iScan tap 4 -si {*}[list "0b11 $bits"]; iApply',
      \ 'iScan tap 4 {*}[list "-so"] \', '  {0b10 01}; iApply'])
call CheckGroup(1, '00', 'pdlNumber')
call CheckGroup(2, 'ns', 'pdlNumber')
call CheckGroup(3, '0b11', 'tclString')
call CheckGroup(3, '$bits', 'tclVarRef')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(4, '\', 'tclLineContinue')
call CheckGroup(5, '01', 'pdlNumber')
call CheckGroup(5, 'iApply', 'pdlCommand')

" Only grouped scan vectors override a quoted value's Tcl string group.
call setline(1, ['iRunLoop {*}{-time} "1.0ns"; iApply',
      \ 'iPDLLevel {*}{1 -version} "STD_1687_2014"; iApply',
      \ 'iRunLoop -time {*}[list "1.0ns"]; iApply',
      \ 'iPDLLevel 1 -version {*}[list "STD_1687_2014"]; iApply'])
for n in [1, 2, 3, 4]
  call CheckGroup(n, n % 2 ? 'ns' : 'STD_1687_2014', 'tclString')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor

call setline(1, ['iScan tap 4 -si \', '{*}[list {0b00 11}]; iApply',
      \ 'iScan tap 4 -so \', '  {*}[list "0b11 00"]; iApply',
      \ 'iRunLoop -time \', '  {*}{{1.0ns}}; iApply',
      \ 'iPDLLevel 1 -version \', '{*}{{STD_1687_2014}}; iApply'])
for n in [2, 4, 6, 8]
  call CheckGroup(n - 1, '\', 'tclLineContinue')
  call CheckGroup(n, '{*}', 'tclExpand')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
call CheckGroup(2, '11', 'pdlNumber')
call CheckGroup(4, '00', 'pdlNumber')
call CheckGroup(6, 'ns', 'pdlNumber')
call CheckGroup(8, 'STD_1687_2014', 'pdlConstant')

" Grouped iScan values use a radix prefix, even after a continued line.
call setline(1, ['iScan tap 8 -si "0b1111 xxxx" -so {0xA 5} -stable',
      \ 'iScan tap 16 -so { 0xAB', '  CD } -si "\', '  0b11110000 \', '  0000xxxx"',
      \ 'iApply', 'iNote "0b11 00"', 'iScan tap 4 -so "12 34"',
      \ 'iScan tap 4 -si "0b10 $bits"', 'iScan tap 4 -si {0b01', 'iApply'])
call CheckGroup(1, '0b1111', 'pdlNumber')
call CheckGroup(1, 'xxxx', 'pdlNumber')
call CheckGroup(1, '5}', 'pdlNumber')
call CheckGroup(1, '-stable', 'pdlOption')
call CheckGroup(2, '0xAB', 'pdlNumber')
call CheckGroup(3, 'CD', 'pdlNumber')
call CheckGroup(4, '0b1111', 'pdlNumber')
call CheckGroup(5, '0000xxxx', 'pdlNumber')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, '0b11', 'tclString')
call CheckGroup(8, '12', 'tclString')
call CheckGroup(9, '$bits', 'tclVarRef')
call CheckGroup(11, 'iApply', 'pdlCommand')

" Exercise each literal verb at a command boundary and as ordinary data.
let commands = split('iPDLLevel iProcsForModule iProc iUseProcNameSpace iPrefix iCall'
      \ . ' iReset iRead iWrite iScan iOverrideScanInterface iApply iClock'
      \ . ' iClockOverride iRunLoop iMerge iTake iRelease iNote iState'
      \ . ' iGetReadData iGetMiscompares iGetStatus iSetFail'
      \ . ' iTopProc iForcePort iComparePort iPulseClock'
      \ . ' iSuspendPdlRetargeting iResumePdlRetargeting iEvent iGoToTapState')
for [pattern, group] in [['%s', 'pdlCommand'], ['{*}{{%s}}', 'pdlCommand'],
      \ ['{*}[list %s]', 'pdlCommand'], ['iProc {%s} {} {}', 'pdlProcedure'],
      \ ['iProc f {%s} $body', ''], ['set data [list {%s}]', ''], ['%s-other', '']]
  call setline(1, map(copy(commands), 'printf(pattern, v:val)'))
  for i in range(len(commands))
    let col = stridx(pattern, '%s') + 1
    call assert_equal(group, synIDattr(synID(i + 1, col, 1), 'name'), getline(i + 1))
  endfor
endfor
call setline(1, ['iTopProc init {} {', '  iNote "iEvent"', '  # iForcePort', '}'])
call CheckGroup(1, 'iTopProc', 'pdlCommand')
call CheckGroup(1, 'init', 'pdlProcedure')
call CheckGroup(2, 'iEvent', 'tclString')
call CheckGroup(3, 'iForcePort', 'tclComment')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/operands.pdl')
" IEEE 7.6(k)(2). A command word can also be a target, enum or procedure.
call setline(1, ['iWrite iApply 0b1; iRead block.iWrite[2] 0b0',
      \ 'iWrite iTopProc SomeEnum; iApply', 'iScan iEvent 8 -si 0xFF',
      \ 'iOverrideScanInterface iRead iWrite -capture on',
      \ 'iProcsForModule iApply', 'iWrite r iCall', 'iCall iApply',
      \ 'set result "[iGetReadData r -hex]"', 'if {$ok} { iRead x; iApply }',
      \ 'iWrite \', '  iReset 0b1', 'iApply', 'set result iWrite'])
for [n, word] in [[1, 'iApply'], [1, 'iWrite['], [2, 'iTopProc'], [2, 'SomeEnum'],
      \ [3, 'iEvent'], [4, 'iRead'], [4, 'iWrite'], [5, 'iApply'], [6, 'iCall'],
      \ [11, 'iReset'], [13, 'iWrite']]
  call CheckGroup(n, word, '')
endfor
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(7, 'iApply', 'pdlProcedure')
call CheckGroup(8, 'iGetReadData', 'pdlCommand')
call CheckGroup(9, 'iRead', 'pdlCommand')
call CheckGroup(9, 'iApply', 'pdlCommand')
call CheckGroup(12, 'iApply', 'pdlCommand')

" IEEE 7.6(k)(6). Only a continued newline carries a pending procedure.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/procedures.pdl')
call setline(1, ['iCall \', '  child.ns::helper', 'iProc \', '  \', '  iApply {} {',
      \ '  iCall\', 'helper', '}', 'iTopProc \', '  init {} {}',
      \ 'iCall', 'iApply', 'set x "[iCall \', '  ns::read]"'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, 'child', 'pdlProcedure')
call CheckGroup(2, 'helper', 'pdlProcedure')
call CheckGroup(4, '\', 'tclLineContinue')
call CheckGroup(5, 'iApply', 'pdlProcedure')
call CheckGroup(7, 'helper', 'pdlProcedure')
call CheckGroup(10, 'init', 'pdlProcedure')
call CheckGroup(12, 'iApply', 'pdlCommand')
call CheckGroup(14, 'ns::read', 'pdlProcedure')

" IEEE 7.6(k)(5–6), H15. A pair of backslashes leaves the newline intact.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/comments.pdl')
call setline(1, ['iApply; # even\\', 'iReset', '  # odd\\\', 'iWrite ignored 1',
      \ 'iRead r', '# even\\\\', 'iApply', 'iApply; # odd\', 'iReset',
      \ 'iRead r', 'iNote -comment "text; # literal"', '  # TODO'])
call CheckGroup(1, '#', 'tclComment')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(4, 'iWrite', 'tclComment')
call CheckGroup(5, 'iRead', 'pdlCommand')
call CheckGroup(7, 'iApply', 'pdlCommand')
call CheckGroup(9, 'iReset', 'tclComment')
call CheckGroup(10, 'iRead', 'pdlCommand')
call CheckGroup(11, '#', 'tclString')
call CheckGroup(12, 'TODO', 'tclTodo')

" Continue command position and argument position separately.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/command-start.pdl')
call setline(1, ['iApply; \', '  iReset', 'if {$ok} { \', '  iApply }',
      \ 'set x foo\\', 'iApply', 'iWrite \', '  \', '  iReset 0b1',
      \ 'iApply;\', 'iRead r', 'set v [\', '  iGetStatus]'])
for [n, word] in [[2, 'iReset'], [4, 'iApply'], [6, 'iApply'], [11, 'iRead'], [13, 'iGetStatus']]
  call CheckGroup(n, word, 'pdlCommand')
endfor
call CheckGroup(9, 'iReset', '')

call setline(1, ['iCall \', '   ', 'iApply', 'iWrite \', '   ', 'iReset'])
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iReset', 'pdlCommand')

" IEEE 7.9.5. Formal names and default values can share command spellings.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/formals.pdl')
call setline(1, ['iProc test {iApply {iRead 0b1}} { iWrite r $iApply; iApply; }',
      \ 'iProc test2 {{iTopProc iCall}} { iRead r; }',
      \ 'iTopProc init {iProc iRead} { iReset; }',
      \ 'iProc \', '  split \', '  {iWrite {iApply 0xF}} { iCall helper; }',
      \ 'iCall test iApply', 'if {$ok} { iApply }'])
for [n, word] in [[1, 'iApply'], [1, 'iRead'], [2, 'iTopProc'], [2, 'iCall'],
      \ [3, 'iProc'], [3, 'iRead'], [6, 'iWrite'], [6, 'iApply'], [7, 'iApply']]
  call CheckGroup(n, word, '')
endfor
call CheckGroup(1, '0b1', 'pdlNumber')
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(1, '$iApply', 'tclVarRef')
call CheckGroup(2, 'iRead', 'pdlCommand')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(5, 'split', 'pdlProcedure')
call CheckGroup(6, '0xF', 'tclNumber')
call CheckGroup(6, 'helper', 'pdlProcedure')
call CheckGroup(8, 'iApply', 'pdlCommand')

" Preserve Tcl values inside IEEE parameter defaults and Tessent strings.
call setline(1, ['iProc load {{high $P} {low $P}} { iRead r; }',
      \ 'iProc run {{mode "setup_run_check"} {empty ""} {value "0x5"}} { iApply; }',
      \ 'iProc p {{iWrite {iApply}}} {# first', '  iApply', '}'])
call CheckGroup(1, '$P', 'tclVarRef')
call CheckGroup(2, 'setup_run_check', 'tclString')
call CheckGroup(2, '""', 'tclString')
call CheckGroup(2, '0x5', 'tclString')
call CheckGroup(3, 'iWrite', '')
call CheckGroup(3, 'iApply', '')
call CheckGroup(3, '#', 'tclComment')
call CheckGroup(4, 'iApply', 'pdlCommand')

" IEEE 7.6(k)(5). The procedure body starts with a command boundary.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/body-comment.pdl')
call setline(1, ['iProc run {} { # comment at body start',
      \ '  iNote -comment "literal { # text"; iApply', '}',
      \ 'iProc check {value} {# ignored 0b1\', '  iReset', '  iApply', '}',
      \ 'iTopProc launch {} \', '  { # TODO\\', '  iWrite pin 0b1', '}'])
call CheckGroup(1, '#', 'tclComment')
call CheckGroup(2, '#', 'tclString')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(4, '0b1', 'tclComment')
call CheckGroup(5, 'iReset', 'tclComment')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(9, '#', 'tclComment')
call CheckGroup(9, 'TODO', 'tclTodo')
call CheckGroup(10, 'iWrite', 'pdlCommand')

call setline(1, ['iProc run {} { \', '  # TODO iApply', '  iApply', '}'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, '#', 'tclComment')
call CheckGroup(2, 'iApply', 'tclComment')
call CheckGroup(3, 'iApply', 'pdlCommand')

" Level-1 iCall takes values. A second braced value does not open a script.
call setline(1, ['iCall helper {literal} {#text}; iApply',
      \ 'iCall \', '  helper {one} {#two}; iRead r'])
call CheckGroup(1, '#text', '')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(3, '#two', '')
call CheckGroup(3, 'iRead', 'pdlCommand')

" Origen e22_original omits the formal list. Still recognize its commands.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/origen.pdl')
call setline(1, ['iProc CheckInstr {', '  iWrite In 0x1;', '  iApply;',
      \ '  iRead Out;', '  iApply;', '}'])
call CheckGroup(1, 'CheckInstr', 'pdlProcedure')
call CheckGroup(2, 'iWrite', 'pdlCommand')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iRead', 'pdlCommand')

call setline(1, ['iProc CheckInstr {', '  iNote -comment {A};', '  iApply;', '}',
      \ 'iProc CheckIf {', '  if {$ok} { iWrite In 0x1; iApply; }', '}'])
call CheckGroup(2, 'iNote', 'pdlCommand')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iWrite', 'pdlCommand')
call CheckGroup(6, 'iApply', 'pdlCommand')

" Tcl code in a PDL file should have exactly the editor's native syntax.
function! TclGroups(lines) abort
  call setline(1, a:lines)
  let result = []
  for n in range(1, len(a:lines))
    let groups = []
    for col in range(1, strlen(getline(n)))
      call add(groups, synIDattr(synID(n, col, 1), 'name'))
    endfor
    call add(result, groups)
  endfor
  return result
endfunction
let script = ['set value 0xFF', 'set mask 0b1x', 'set wait 400ns',
      \ 'set reg0xFF 0x01', 'set values [list a0xCAFE STD_1687_2014]',
      \ 'set spec STD_1687_2014', 'puts -time', 'set flags [list -hex -after]',
      \ 'set result "[list -si 0xFA]"', 'set data -si "0b1 000"',
      \ 'if {$value} { puts "$value [expr {1 + 2}]" }',
      \ '# TODO iWrite -hex', 'puts \', '  -status',
      \ 'proc check {arg} { return [string length $arg] }',
      \ 'set payload {  iWrite bogus', '  unmatched [ is literal data  }',
      \ 'puts {iRead r 0b10}', 'set commands [list {iApply; iReset}]',
      \ 'set words [list {iRead} {iApply}]', 'set words [list cmd {iWrite r}]',
      \ 'puts -nonewline {iRead r 0b10}', 'puts -nonewline stderr {iApply}',
      \ 'set data {outer {iWrite pin; iApply} tail}', 'set data {escaped \}; iReset}',
      \ 'set data [list {iRead} x {iWrite} $arg {iApply}]',
      \ 'lappend names {iWrite}', 'append name {iRead}', 'return {iApply}',
      \ 'set $long_variable_name {iWrite}', 'set data [list $key {iReset}]',
      \ 'set ${var} {iRead}', 'puts ${channel} {iApply}', 'set {name} {iWrite}',
      \ 'set x "[list $y {iRead}]"', 'set "name" {iRead}', 'set b [list "key" {iWrite}]',
      \ 'set names {"iRead" iWrite}', 'puts {"iApply" "iWrite"}',
      \ 'set names [list {"iRead" iApply}]', 'set tags {{"iReset" x} y}',
      \ 'proc helper {iRead iApply} {puts $iRead}',
      \ 'proc test {{iApply 0b1}} {puts $iApply}',
      \ 'proc ns::helper {{iReset {iApply}}} {puts $iReset}',
      \ 'foreach x {{{{iRead}}}} {puts $x}', 'lmap x {{{{{iReset}}}}} y {iWrite} {puts $y}',
      \ 'foreach word {iRead iWrite} {puts $word}', 'lmap {x y} {iCall read} {list $x $y}',
      \ 'foreach x {iRead iWrite} y {iApply iReset} {puts $y}',
      \ 'foreach x {foo {iRead} bar} {puts $x}', 'set x [list "iRead" {iWrite}]',
      \ "set x\x0b{iRead 0b1}", "if\x0c{\"iRead\" eq $cmd} {puts yes}",
      \ 'iRead-other r 0b1', 'iReset::helper -sync', 'iApply$mode -time 0b1',
      \ 'set x [iGetStatus-debug -clear]', 'eval [list iRead-debug r 0b1]',
      \ '{*}[list iRead-debug] r 0b1', '{*}{iRead-debug} r 0b1']
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/native.tcl')
let native = TclGroups(script)
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/native.pdl')
let overlay = TclGroups(script)
for i in range(len(script))
  call assert_equal(native[i], overlay[i], script[i])
endfor

call setline(len(script) + 1, 'set data {iApply}; if {$ok} {iRead r 0b1}')
call CheckGroup(len(script) + 1, 'iApply', '')
call CheckGroup(len(script) + 1, 'iRead', 'pdlCommand')

" Boundaries between PDL arguments, Tcl commands and command substitutions.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/mixed.pdl')
call setline(1, ['iRead bus[3:0] 0xFF; set v -hex', 'iWrite r 0xAX; puts 0b1x',
      \ 'set r "[iGetReadData reg -hex] [list -time]"',
      \ 'iWrite reg [expr {1 + 2}] -after 1ns; set v STD_1687_2014',
      \ 'iRunLoop \', '  -time 400ns', 'set flag -time',
      \ 'iCall read_value 0b01', 'iRead r 0b1; iNote "0b1x -time"',
      \ 'iRunLoop \', '-tck 2', 'iWrite r 0b0\\', 'iApply',
      \ 'iCall helper {iRead} {iWrite} 0b01', 'iNote {literal; iApply} -status'])
call CheckGroup(1, '0xFF', 'tclNumber')
call CheckGroup(1, '-hex', '')
call CheckGroup(2, '0xAX', 'pdlNumber')
call CheckGroup(2, '0b1x', '')
call CheckGroup(3, '-hex', 'pdlOption')
call assert_notequal('pdlOption', synIDattr(synID(3, stridx(getline(3), '-time') + 1, 1), 'name'))
call CheckGroup(4, '-after', 'pdlOption')
call CheckGroup(4, '1ns', 'pdlNumber')
call CheckGroup(4, 'STD_1687_2014', '')
call CheckGroup(6, '-time', 'pdlOption')
call CheckGroup(6, '400ns', 'pdlNumber')
call CheckGroup(7, '-time', '')
call CheckGroup(8, '0b01', 'pdlNumber')
call CheckGroup(9, '-time', 'tclString')
call CheckGroup(11, '-tck', 'pdlOption')
call CheckGroup(13, 'iApply', 'pdlCommand')
call CheckGroup(14, 'iWrite', '')
call CheckGroup(14, '0b01', 'pdlNumber')
call CheckGroup(15, 'iApply', '')
call CheckGroup(15, '-status', 'pdlOption')

" Tcl supplies dynamic procedure names, braced data and escaped brackets.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/values.pdl')
call setline(1, ['iCall {helper} 0b01', 'iCall $target 0b01',
      \ 'iCall [list helper] 0b01', 'iWrite r {0b11}',
      \ 'iNote {first', ' iApply', '} -status',
      \ 'iNote -comment \[', 'set x 42; # TODO', 'iApply; # hi',
      \ 'iNote -comment \\[iGetStatus -clear]', 'iApply; # done'])
for n in [1, 2, 3]
  call CheckGroup(n, '0b01', 'pdlNumber')
endfor
call CheckGroup(2, '$target', 'tclVarRef')
call CheckGroup(3, 'list', 'tclCommand')
call CheckGroup(4, '0b11', 'pdlNumber')
call CheckGroup(6, 'iApply', '')
call CheckGroup(7, '-status', 'pdlOption')
call CheckGroup(8, '\[', 'tclSpecial')
call CheckGroup(9, 'TODO', 'tclTodo')
call CheckGroup(10, '#', 'tclComment')
call CheckGroup(11, 'iGetStatus', 'pdlCommand')
call CheckGroup(11, '-clear', 'pdlOption')
call CheckGroup(12, '#', 'tclComment')


" Level 1, S02 and T11. Literal expansions provide PDL arguments.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/expanded.pdl')
call setline(1, ['iGetStatus {*}{-clear}', 'iRunLoop {*}{-time 2.0ps}',
      \ 'iPDLLevel {*}{0\', '  -version STD_1687_2014}',
      \ 'iPDLLevel 0 {*}[list -version STD_1687_2014]',
      \ 'iScan {*}{port 4 -si {0b11 00} -stable}',
      \ 'iNote {*}{-comment {iWrite r; iApply}}; iRead r',
      \ 'iApply {*}$args', 'set flags [list -version STD_1687_2014]',
      \ 'iNote {-time 400ns}', 'iApply {*}[get_flags -version]'])
call CheckGroup(1, '{*}', 'tclExpand')
call CheckGroup(1, '-clear', 'pdlOption')
call CheckGroup(2, '-time', 'pdlOption')
call CheckGroup(2, '2.0ps', 'pdlNumber')
for n in [4, 5]
  call CheckGroup(n, '-version', 'pdlOption')
  call CheckGroup(n, 'STD_1687_2014', 'pdlConstant')
endfor
call CheckGroup(5, 'list', 'tclCommand')
call CheckGroup(6, '-si', 'pdlOption')
call CheckGroup(6, '00}', 'pdlNumber')
call CheckGroup(6, '-stable', 'pdlOption')
call CheckGroup(7, 'iWrite', '')
call CheckGroup(7, 'iApply', '')
call CheckGroup(7, 'iRead', 'pdlCommand')
call CheckGroup(8, '$args', 'tclVarRef')
call CheckGroup(9, '-version', '')
call CheckGroup(10, '-time', '')
call CheckGroup(11, '-version', 'tclEmbeddedStatement')


" IEEE 7.5.3, 7.8 and M07. A numeric vector index is not a Tcl command.
call setline(1, ['iRunLoop 2 -sck a[0b1:0x1]', 'iRead data[0B11] 0b01',
      \ 'iRead data[0x7:0b0] 0xFF', 'iWrite r [iGetReadData r -hex]',
      \ 'iWrite r [list 0b1]', 'iRead data[$msb:0] 0b1'])
call CheckGroup(1, '0b1', 'pdlNumber')
call CheckGroup(1, '0x1', 'tclNumber')
call CheckGroup(2, '0B11', 'pdlNumber')
call CheckGroup(3, '0b0', 'pdlNumber')
call CheckGroup(4, 'iGetReadData', 'pdlCommand')
call CheckGroup(4, '-hex', 'pdlOption')
call CheckGroup(5, '0b1', 'tclEmbeddedStatement')
call CheckGroup(6, '$msb', 'tclVarRef')


" K04. Braces may surround one command word or option in a literal list.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/braced-words.pdl')
call setline(1, ['{*}{{iPDLLevel} 1 {-version} STD_1687_2014}',
      \ 'iPDLLevel "0" {-version} "STD_1687_2014"',
      \ 'iGetStatus {*}{{-clear}}', 'iNote {-time 1ns}; set x {-version}'])
call CheckGroup(1, 'iPDLLevel', 'pdlCommand')
call CheckGroup(1, '-version', 'pdlOption')
call CheckGroup(1, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(2, '-version', 'pdlOption')
call CheckGroup(2, 'STD_1687_2014', 'tclString')
call CheckGroup(3, '-clear', 'pdlOption')
call CheckGroup(4, '-time', '')
call CheckGroup(4, '-version', '')


" A Tcl comment inside a data word must not hide subsequent PDL commands.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/recovery.pdl')
call setline(1, ['set data {foo; #comment}', 'iApply',
      \ 'set data {outer {a; #inner} tail', '  iRead literal}', 'iReset',
      \ 'iScan {*}{{port} 4 {-si} {0b11 00} {-so} "0b00 11" -stable}'])
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iRead', '')
call CheckGroup(5, 'iReset', 'pdlCommand')
call CheckGroup(6, '00}', 'pdlNumber')
call CheckGroup(6, '11"', 'pdlNumber')
call CheckGroup(6, '-stable', 'pdlOption')

" Recover on the next command while typing a list with a missing delimiter.
for opener in ['{*}{', '{*}[list ']
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/unfinished.pdl')
  call setline(1, ['iApply ' . opener . '-after 1ns', 'iApply', 'iRead r 0b1'])
  call CheckGroup(2, 'iApply', 'pdlCommand')
  call CheckGroup(3, 'iRead', 'pdlCommand')
endfor

" 7.9.5 and level 1. Variable names and argument lists still introduce bodies.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/computed.pdl')
call setline(1, ['iProc $name {iApply} {# body', ' iRead r', '}',
      \ 'iTopProc run $args {# top', ' iApply', '}',
      \ 'iProc ${ns::procName} $::args {# first', ' iWrite r 0b1', '}',
      \ 'iProc run {{a {{iWrite}}}} {# nested', ' iApply', '}'])
call CheckGroup(1, '$name', 'tclVarRef')
call CheckGroup(1, 'iApply', '')
call CheckGroup(4, '$args', 'tclVarRef')
call CheckGroup(7, '${ns::procName}', 'tclVarRef')
call CheckGroup(7, '$::args', 'tclVarRef')
call CheckGroup(10, 'iWrite', '')
for n in [1, 4, 7, 10]
  call CheckGroup(n, '#', 'tclComment')
  call CheckGroup(n + 1, 'i', 'pdlCommand')
endfor

call setline(1, ['iProc run {iApply \', '  {iWrite 0b1}} {# start', '  iRead r', '}'])
call CheckGroup(1, 'iApply', '')
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, 'iWrite', '')
call CheckGroup(2, '#', 'tclComment')
call CheckGroup(3, 'iRead', 'pdlCommand')

" A literal list supplies a command only where Tcl actually runs it.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/dispatch.pdl')
call setline(1, ['{*}[list iRead reg 0b1]', 'eval [list iRunLoop -time 1.0ms]',
      \ 'if {$ok} { eval [list iCall run $arg] }',
      \ 'set cmd [list iWrite r 0b1]', 'puts {*}[list iRead r 0b1]',
      \ 'set result [list iApply]', 'set x [eval [list iGetStatus -clear]]',
      \ 'set data {eval [list iWrite r 0b1]}', 'eval [list $cmd iRead -time]'])
call CheckGroup(1, 'list', 'tclCommand')
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(1, '0b1', 'pdlNumber')
call CheckGroup(2, 'iRunLoop', 'pdlCommand')
call CheckGroup(2, '-time', 'pdlOption')
call CheckGroup(3, 'run', 'pdlProcedure')
call CheckGroup(3, '$arg', 'tclVarRef')
call CheckGroup(4, 'iWrite', '')
call CheckGroup(5, 'iRead', '')
call CheckGroup(6, 'iApply', '')
call CheckGroup(7, 'iGetStatus', 'pdlCommand')
call CheckGroup(7, '-clear', 'pdlOption')
call CheckGroup(8, 'iWrite', '')
call CheckGroup(9, 'iRead', '')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/quoted-list.pdl')
call setline(1, ['set words [list {foo} x "z" {iApply}]', 'iApply',
      \ 'set words [list {foo} "z" {iRead}]', 'iRead r'])
for n in [1, 3]
  call CheckGroup(n, 'z', 'tclString')
  call CheckGroup(n, n == 1 ? 'iApply' : 'iRead', '')
  call CheckGroup(n + 1, 'i', 'pdlCommand')
endfor

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/embedded-list.pdl')
call setline(1, ['set x "[eval [list iGetStatus -clear]] tail"',
      \ 'iWrite r [{*}[list iGetStatus -clear]] 0b01', 'iRead r'])
for n in [1, 2]
  call CheckGroup(n, 'iGetStatus', 'pdlCommand')
  call CheckGroup(n, '-clear', 'pdlOption')
endfor
call CheckGroup(1, 'tail', 'tclString')
call CheckGroup(2, '0b01', 'pdlNumber')
call CheckGroup(3, 'iRead', 'pdlCommand')

" Q01 and Q03. A quoted or list-supplied formal list still precedes a body.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tcl-formals.pdl')
call setline(1, ['iProc f "$formals" {# first', ' iApply', '}',
      \ 'iProc f [list a b] {# second', ' iRead r', '}',
      \ 'iTopProc "$name" [list iRead iWrite] {# third', ' iReset', '}',
      \ 'iProc "helper" {iWrite} {# fourth', ' iApply', '}'])
call CheckGroup(1, '"', 'tclString')
call CheckGroup(1, '$formals', 'tclVarRef')
call CheckGroup(4, 'list', 'tclCommand')
call CheckGroup(7, '$name', 'tclVarRef')
call CheckGroup(7, 'iRead', '')
call CheckGroup(10, 'helper', 'tclString')
call CheckGroup(10, 'iWrite', '')
for n in [1, 4, 7, 10]
  call CheckGroup(n, '#', 'tclComment')
  call CheckGroup(n + 1, 'i', 'pdlCommand')
endfor

" 7.9.8 and S02. Tcl may quote a call target or supply it in a list.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/call-words.pdl')
call setline(1, ['iCall {u.proc} 0b1', 'iCall {*}{u.proc 0b1}',
      \ 'iCall {*}[list u.proc 0b1]', 'iCall {*}$args', 'iCall {*}[list $name 0b1]',
      \ 'iCall "u.proc" 0b1; iApply', 'iCall "$target" 0b1', 'iRead r',
      \ 'iWrite iCall {*}{ON}', 'iCall f {*}{value}'])
for n in [1, 2, 3]
  call CheckGroup(n, 'u.proc', 'pdlProcedure')
endfor
for n in [2, 3, 4, 5]
  call CheckGroup(n, '{*}', 'tclExpand')
endfor
for n in [1, 2, 3, 5, 6, 7]
  call CheckGroup(n, '0b1', 'pdlNumber')
endfor
call CheckGroup(3, 'list', 'tclCommand')
call CheckGroup(4, '$args', 'tclVarRef')
call CheckGroup(5, '$name', 'tclVarRef')
call CheckGroup(6, 'u.proc', 'tclString')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, '$target', 'tclVarRef')
call CheckGroup(8, 'iRead', 'pdlCommand')
call CheckGroup(9, 'ON', '')
call CheckGroup(10, 'value', '')

" A Tcl script in brackets can contain real commands after a separator.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/formal-scripts.pdl')
call setline(1, ['iProc g [list a; iGetStatus -clear; list x] {# body', ' iApply', '}',
      \ 'iProc h [list a \', ' b] {# continued', ' iReset', '}'])
call CheckGroup(1, 'iGetStatus', 'pdlCommand')
call CheckGroup(1, '-clear', 'pdlOption')
call CheckGroup(1, '#', 'tclComment')
call CheckGroup(4, '\', 'tclLineContinue')
call CheckGroup(5, '#', 'tclComment')
call CheckGroup(6, 'iReset', 'pdlCommand')

" Tcl builtins can be procedure names. Only the first list item is the target.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/expanded-targets.pdl')
call setline(1, ['iCall {*}[list read 0b1]', 'iCall {*}[list {u.proc} 0b1]',
      \ 'iCall \', '  {*}[list u.proc 0b1]', 'iCall {*}{{u.proc} 0b1}',
      \ 'iCall "unfinished', 'iApply', 'iRead r 0b1'])
call CheckGroup(1, 'read', 'pdlProcedure')
for n in [2, 4, 5]
  call CheckGroup(n, 'u.proc', 'pdlProcedure')
  call CheckGroup(n, '0b1', 'pdlNumber')
endfor
call CheckGroup(7, 'iApply', 'pdlCommand')
call CheckGroup(8, 'iRead', 'pdlCommand')

" K04, K05 and T11. Preserve physical lines, including list whitespace.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/list-head.pdl')
call setline(1, ["\x0biPDLLevel 0 -version STD_1687_2014",
      \ "iPDLLevel {*}{0\x0b-version\x0cSTD_1687_2014}",
      \ '{*}{} iPDLLevel 0 -version STD_1687_2014',
      \ '{*}{iPDLLevel} 0 -version STD_1687_2014',
      \ '{*}{iPDLLevel\', '  0} {*}{-version\', ' STD_1687_2014}; set a 1',
      \ 'iRunLoop\', ' -time 1.0ms', 'puts {*}{iRead r}', 'set data {*}{iApply}',
      \ '  {*}{iRead r}', 'set a "x"; {*}"iProc\', '  f {} {iApply;}"', 'iRead r 0b1'])
for n in range(1, 4)
  call CheckGroup(n, 'iPDLLevel', 'pdlCommand')
  call CheckGroup(n, '-version', 'pdlOption')
  call CheckGroup(n, 'STD_1687_2014', 'pdlConstant')
endfor
call CheckGroup(5, '\', 'tclLineContinue')
call CheckGroup(6, '-version', 'pdlOption')
call CheckGroup(7, 'STD_1687_2014', 'pdlConstant')
call CheckGroup(7, 'set', 'tclCommand')
call CheckGroup(9, '-time', 'pdlOption')
call CheckGroup(9, '1.0ms', 'pdlNumber')
call CheckGroup(10, 'iRead', '')
call CheckGroup(11, 'iApply', '')
call CheckGroup(12, 'iRead', 'pdlCommand')
call CheckGroup(13, 'iProc', 'pdlCommand')
call CheckGroup(14, 'f', 'pdlProcedure')
call CheckGroup(14, 'iApply', 'pdlCommand')
call CheckGroup(15, 'iRead', 'pdlCommand')

" S02-body-ok, Q01-bound-folded and T11-nested expand declaration fields.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/declaration-lists.pdl')
call setline(1, ['iProc {*}{run {} {# start', ' iWrite r 1}}',
      \ 'iProc f {*}{iRead {# scalar', ' iApply;}}',
      \ 'iProc f {*}{{iApply {x\', '  3}} {# nested', ' iRead r;}}',
      \ 'iProc f {*}{x} {# body', ' iApply;}', 'iProc f {*}$fields {# dynamic',
      \ ' iReset;}', 'iProc {*}$declaration'])
for n in [1, 3, 5, 8, 10, 12]
  call CheckGroup(n, '{*}', 'tclExpand')
endfor
call CheckGroup(1, 'run', 'pdlProcedure')
call CheckGroup(3, 'iRead', '')
call CheckGroup(5, 'iApply', '')
call CheckGroup(5, '\', 'tclLineContinue')
call CheckGroup(10, '$fields', 'tclVarRef')
call CheckGroup(12, '$declaration', 'tclVarRef')
for n in [1, 3, 6, 8, 10]
  call CheckGroup(n, '#', 'tclComment')
  call CheckGroup(n + 1, 'i', 'pdlCommand')
endfor

" 7.6(k) and 7.9.21. Nested text and escaped braces stay in the note.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/nested-note.pdl')
call setline(1, ['iNote -comment {outer [iRead r] {inner}; iApply}; iReset',
      \ 'iNote {literal \} ; iWrite r} -status; iRead x 0b1',
      \ 'iNote {before {nested {detail}}', '  iReset; after} -status',
      \ 'iCall f {value {nested}} 0b11', 'iNote -status "[iGetStatus -clear]"'])
call CheckGroup(1, 'iRead', '')
call CheckGroup(1, 'iApply', '')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iWrite', '')
call CheckGroup(2, '-status', 'pdlOption')
call CheckGroup(2, 'iRead', 'pdlCommand')
call CheckGroup(4, 'iReset', '')
call CheckGroup(4, '-status', 'pdlOption')
call CheckGroup(5, '0b11', 'pdlNumber')
call CheckGroup(6, 'iGetStatus', 'pdlCommand')
call CheckGroup(6, '-clear', 'pdlOption')

" 7.5.3 and 7.8. Either endpoint can be a formal argument.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/mixed-index.pdl')
call setline(1, ['iRead r[$hi:0b1] 0b0', 'iWrite bus[0b11:$lo] 0x0',
      \ 'set x [iGetReadData r[$hi:0b1] -hex]', 'iState r[$hi:$lo] 0b0',
      \ 'iWrite r [$cmd 0b1]', 'set x [$cmd 0b1]'])
call CheckGroup(1, '$hi', 'tclVarRef')
call CheckGroup(1, '0b1', 'pdlNumber')
call CheckGroup(2, '0b11', 'pdlNumber')
call CheckGroup(2, '$lo', 'tclVarRef')
call CheckGroup(3, '0b1', 'pdlNumber')
call CheckGroup(3, '-hex', 'pdlOption')
call CheckGroup(4, '$lo', 'tclVarRef')
call CheckGroup(5, '$cmd', 'tclVarRef')
call CheckGroup(5, '0b1', 'tclEmbeddedStatement')
call CheckGroup(6, '0b1', '')

" A data word ends before the next command, even without a space.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/literal-boundaries.pdl')
call setline(1, ['puts {hello};iCall {read} 0b1; iApply',
      \ 'puts {iApply};if {$x} { iRead r; iReset }', 'puts {iRead} {iApply}',
      \ 'iWrite r [$cmd] 0b1', 'iRead r[$bit] 0b1',
      \ 'iNote -comment {x {nested} " y}; iApply', 'iReset'])
call CheckGroup(1, 'read', 'pdlProcedure')
call CheckGroup(1, '0b1', 'pdlNumber')
call CheckGroup(2, 'iApply', '')
call CheckGroup(2, 'iRead', 'pdlCommand')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(3, 'iRead', '')
call CheckGroup(3, 'iApply', '')
call CheckGroup(4, '[', 'tclEmbeddedStatement')
call CheckGroup(4, ']', 'tclEmbeddedStatement')
call CheckGroup(5, '[', '')
call CheckGroup(5, '$bit', 'tclVarRef')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, 'iReset', 'pdlCommand')

" K04. A braced command name still dispatches to its own syntax.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/braced-verb.pdl')
call setline(1, ['{*}{{iProc} run {} { iWrite a 0b1; iApply }}',
      \ 'set x "[{*}{{iGetStatus} -clear}]"', 'iWrite r [{*}{{iGetStatus} -clear}]',
      \ '{*}{{iUnknown} -time 0b1}'])
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, '-clear', 'pdlOption')
call CheckGroup(3, '-clear', 'pdlOption')
call CheckGroup(4, '-time', '')
call CheckGroup(4, '0b1', '')

" 7.9.5 and Q03. A literal procedure name can be a braced Tcl word.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/declaration-words.pdl')
call setline(1, ['iProc {read} {iApply} {iRead r}', 'iTopProc {iReset} {iWrite} {iApply}',
      \ 'iProc {*}{ {run} {iNote} { iWrite a 0b1 }}',
      \ 'iProc [format "%s" $name] {iReset} {iApply}',
      \ 'iProc [iGetReadData reg -hex] {iWrite} {iRead x}',
      \ 'iProc [choose] {{iRead 0b1}} {iReset}', 'set name [format "%s" $name]'])
for [n, name, formal, body] in [[1, 'read', 'iApply', 'iRead'], [2, 'iReset', 'iWrite', 'iApply'],
      \ [3, 'run', 'iNote', 'iWrite'], [4, '', 'iReset', 'iApply'],
      \ [5, '', 'iWrite', 'iRead'], [6, '', 'iRead', 'iReset']]
  if !empty(name)
    call CheckGroup(n, name, 'pdlProcedure')
  endif
  call CheckGroup(n, formal, '')
  call CheckGroup(n, body, 'pdlCommand')
endfor
for n in [4, 7]
  call CheckGroup(n, 'format', 'tclCommand')
  call CheckGroup(n, '%s', 'tclString')
  call CheckGroup(n, '$name', 'tclVarRef')
endfor
call CheckGroup(5, 'iGetReadData', 'pdlCommand')
call CheckGroup(5, '-hex', 'pdlOption')
call CheckGroup(6, '0b1', 'pdlNumber')

" K04, S02 and T11. A command expansion can end before the next field.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/split-commands.pdl')
call setline(1, ['{*}{iCall} read 0b1', '{*}{{iCall} read 0b1}',
      \ '{*}"iCall" read 0b1', '{*}[list iCall] read 0b1',
      \ '{*}{iProc} run {iReset} {iApply}', '{*}{{iProc} run {iReset} {iApply}}',
      \ '{*}"iTopProc" run {iReset} {iApply}', '{*}[list iProc] run {iReset} {iApply}',
      \ '{*}{iProc run} {iReset} {iApply}', '{*}{{iProc}} run {iReset} {iApply}',
      \ '{*}{iProc run {iReset}} {iApply}', '{*}[list iRunLoop] -time 1.0ms',
      \ '{*}{{iRunLoop}} -time 1.0ms', 'set x "[{*}{{iCall} read 0b1}]"',
      \ '{*}{iUnknown} -time 0b1', '{*}"iUnknown" -time 0b1',
      \ '{*}{iUnknown x} -time 0b1', 'puts {*}[list iCall] read 0b1'])
for n in [1, 2, 3, 4, 14]
  call CheckGroup(n, 'iCall', 'pdlCommand')
  call CheckGroup(n, 'read', 'pdlProcedure')
  call CheckGroup(n, '0b1', 'pdlNumber')
endfor
for n in range(5, 11)
  call CheckGroup(n, 'run', 'pdlProcedure')
  call CheckGroup(n, 'iReset', '')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
for n in [12, 13]
  call CheckGroup(n, 'iRunLoop', 'pdlCommand')
  call CheckGroup(n, '-time', 'pdlOption')
  call CheckGroup(n, '1.0ms', 'pdlNumber')
endfor
for n in [15, 16, 17]
  call CheckGroup(n, '0b1', '')
endfor
call CheckGroup(18, 'iCall', '')
call CheckGroup(18, 'read', 'tclCommand')

" Q01 and Q03. The argument list and body can follow nested substitutions.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/computed-fields.pdl')
call setline(1, ['iProc [format %s [choose]] {iWrite} {iRead r}',
      \ 'iProc [choose [iGetStatus -clear]] {iReset} {iApply}',
      \ 'iProc f [get_args] {# head', ' iRead r', '}',
      \ 'iProc f [list [format %s iWrite]] {# head', ' iApply', '}',
      \ '{*}{iProc f {iWrite}} {# head', ' iApply', '}',
      \ 'iProc f {{x [choose]}} {iApply}', 'iProc [broken', 'iRead r'])
call CheckGroup(1, 'format', 'tclCommand')
call CheckGroup(1, 'iWrite', '')
call CheckGroup(2, 'iGetStatus', 'pdlCommand')
call CheckGroup(2, '-clear', 'pdlOption')
call CheckGroup(2, 'iReset', '')
call CheckGroup(6, 'iWrite', '')
call CheckGroup(12, 'choose', '')
call CheckGroup(14, 'iRead', 'pdlCommand')
for n in [3, 6, 9]
  call CheckGroup(n, '#', 'tclComment')
  call CheckGroup(n + 1, 'i', 'pdlCommand')
endfor

" 7.9.5, Q01. A body supplied by Tcl still follows a literal formal list.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/body-words.pdl')
call setline(1, ['iProc f {iRead} $body', 'iProc f {iRead} [choose]',
      \ 'iProc f {iRead} "puts $arg"', 'iProc f {iRead} {*}$body',
      \ 'iProc f {*}$empty {iRead} {iApply}', 'iProc f {*}$fields {iReset}',
      \ 'iProc f {*}$empty {iRead} $body', 'iProc f { iWrite r 0b1 }'])
for n in [1, 2, 3, 4, 5, 7]
  call CheckGroup(n, 'iRead', '')
endfor
call CheckGroup(1, '$body', 'tclVarRef')
call CheckGroup(3, 'puts', 'tclString')
call CheckGroup(5, '{*}', 'tclExpand')
call CheckGroup(5, '$empty', 'tclVarRef')
call CheckGroup(5, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iReset', 'pdlCommand')
call CheckGroup(8, 'iWrite', 'pdlCommand')

" P4. Only literal PDL defaults receive PDL number highlighting.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/formal-tcl.pdl')
call setline(1, ['iProc f [getargs 0b1] {iApply}', 'iProc f [list [list x 0b1]] {iApply}',
      \ 'set args [list [list x 0b1]]', 'iProc f {{x 0b1}} {iApply}'])
for n in [1, 2, 3]
  call CheckGroup(n, '0b1', '')
endfor
call CheckGroup(4, '0b1', 'pdlNumber')

" Switches and procedure fields after a partial command list.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/command-prefix.pdl')
call setline(1, ['{*}"iProc run" {iReset} {iApply}', '{*}[list iProc run] {iReset} {iApply}',
      \ '{*}[list iRunLoop 4] -tck', '{*}{{iRunLoop} 4} -tck',
      \ '{*}[list iCall read] 0b1', '{*}{{iCall} read} 0b1',
      \ '{*}[list iUnknown 4] -time 0b1', 'set c [list iRunLoop 4]'])
for n in [1, 2]
  call CheckGroup(n, 'run', 'pdlProcedure')
  call CheckGroup(n, 'iReset', '')
  call CheckGroup(n, 'iApply', 'pdlCommand')
endfor
for n in [3, 4]
  call CheckGroup(n, 'iRunLoop', 'pdlCommand')
  call CheckGroup(n, '-tck', 'pdlOption')
endfor
for n in [5, 6]
  call CheckGroup(n, 'read', 'pdlProcedure')
  call CheckGroup(n, '0b1', 'pdlNumber')
endfor
call CheckGroup(7, '0b1', '')
call CheckGroup(8, 'iRunLoop', '')

" T11-level. A continued expansion still supplies the command's arguments.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/continued-prefix.pdl')
call setline(1, ['{*}{iPDLLevel \', '  1 -version STD_1687_2014}',
      \ '{*}{iRunLoop 4 \', ' -tck}', '{*}[list iRunLoop 4 \', ' -tck]',
      \ '{*}"iRunLoop 4 \', ' -tck"', 'iApply'])
call CheckGroup(2, '-version', 'pdlOption')
call CheckGroup(2, 'STD_1687_2014', 'pdlConstant')
for n in [4, 6, 8]
  call CheckGroup(n - 1, '\', 'tclLineContinue')
  call CheckGroup(n, '-tck', 'pdlOption')
endfor
call CheckGroup(9, 'iApply', 'pdlCommand')

" 7.9.5, 7.9.21 and Level 1. Nesting does not change a word's role.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/deep-words.pdl')
let data = repeat('{', 24) . 'iWrite r; iReset' . repeat('}', 24)
let expr = repeat('[choose ', 12) . '[iGetStatus -clear]' . repeat(']', 12)
call setline(1, ['iNote {before ' . data . '; iApply} -status; iRead r',
      \ 'iCall helper ' . data . ' 0b11',
      \ 'iNote {first', data, ' iReset', '} -comment end; iApply',
      \ 'iProc ' . expr . ' {iReset} {iApply}',
      \ 'iProc run ' . expr . ' {# body', ' iApply', '}',
      \ 'iProc run {a {b ' . data . '}} {# body', ' iApply', '}'])
for n in [1, 2, 4, 11]
  call CheckGroup(n, 'iWrite', '')
  call CheckGroup(n, 'iReset', '')
endfor
call CheckGroup(1, 'iApply', '')
call CheckGroup(1, '-status', 'pdlOption')
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(2, '0b11', 'pdlNumber')
call CheckGroup(5, 'iReset', '')
call CheckGroup(6, '-comment', 'pdlOption')
call CheckGroup(6, 'iApply', 'pdlCommand')
for n in [7, 8]
  call CheckGroup(n, 'iGetStatus', 'pdlCommand')
  call CheckGroup(n, '-clear', 'pdlOption')
endfor
call CheckGroup(7, 'iReset', '')
call CheckGroup(7, 'iApply', 'pdlCommand')
for n in [8, 11]
  call CheckGroup(n, '#', 'tclComment')
  call CheckGroup(n + 1, 'iApply', 'pdlCommand')
endfor
unlet data expr

" The first statement in a body without formals may contain a two-word value.
call setline(1, ['iProc f {iNote {hello world}; iApply}',
      \ 'iProc f { if {true && $v} { iReset } }',
      \ 'iNote {a " {b} ; iWrite} -status; iApply'])
call CheckGroup(1, 'iNote', 'pdlCommand')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(3, 'iWrite', '')
call CheckGroup(3, '-status', 'pdlOption')
call CheckGroup(3, 'iApply', 'pdlCommand')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/partial-value.pdl')
call setline(1, ['iNote {unfinished', 'iApply', 'iRead r',
      \ 'iProc foo {} { iWrite a 0b1 }', 'iReset'])
call CheckGroup(4, 'iProc', 'pdlCommand')
call CheckGroup(5, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iRead', 'pdlCommand')

" A nested substitution has more words before the field closes.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/field-tail.pdl')
call setline(1, ['iProc [format "%s_%s" [choose] $tag] {iApply} {# head',
      \ ' iRead r', '}',
      \ 'iProc f [list [choose] $args] {# body', ' iReset', '}',
      \ 'iProc run {iNote {before {nested} after}; iReset}',
      \ 'iProc run {iCall proc {foo {bar}}; iApply}',
      \ 'iNote {say "hello {foo}"} -status; iApply'])
call CheckGroup(1, '$tag', 'tclVarRef')
call CheckGroup(1, 'iApply', '')
call CheckGroup(1, '#', 'tclComment')
call CheckGroup(4, '#', 'tclComment')
call CheckGroup(7, 'iNote', 'pdlCommand')
call CheckGroup(7, 'iReset', 'pdlCommand')
call CheckGroup(8, 'iCall', 'pdlCommand')
call CheckGroup(8, 'iApply', 'pdlCommand')
call CheckGroup(9, 'hello', 'tclString')
call CheckGroup(9, '-status', 'pdlOption')
call CheckGroup(9, 'iApply', 'pdlCommand')

" A balanced multiline note can contain a whole command with a braced value.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/nested-data.pdl')
call setline(1, ['iNote {begin', '  iWrite pin {test}', '} -status; iApply',
      \ 'iProc f {{a {foo}}', ' {b {{iRead}}}} {# head', ' iReset', '}',
      \ 'iProc f {{x {abc {{iWrite}}}} z} {# tail', ' iApply', '}'])
call CheckGroup(2, 'iWrite', '')
call CheckGroup(3, '-status', 'pdlOption')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(5, 'iRead', '')
call CheckGroup(5, '#', 'tclComment')
call CheckGroup(8, 'iWrite', '')
call CheckGroup(8, '#', 'tclComment')

" Level 1 accepts command words quoted as a whole. Ordinary data stays Tcl.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/command-words.pdl')
call setline(1, ['{iRead} r 0b11', '"iWrite" r 0b01', 'if {$ok} { {iCall} read 0b1 }',
      \ '"iProc" run {iReset} {# body', ' iApply', '}',
      \ 'set x ["iGetStatus" -clear]', 'set x [{iGetStatus} -clear]',
      \ 'puts "iRead"', 'set x {iApply}', 'set x "iGetStatus -clear"',
      \ '"iRead-more" r 0b11', '"iRead"$mode r 0b11'])
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(1, '0b11', 'pdlNumber')
call CheckGroup(2, 'iWrite', 'pdlCommand')
call CheckGroup(2, '0b01', 'pdlNumber')
call CheckGroup(3, 'read', 'pdlProcedure')
call CheckGroup(3, '0b1', 'pdlNumber')
call CheckGroup(4, 'run', 'pdlProcedure')
call CheckGroup(4, 'iReset', '')
call CheckGroup(4, '#', 'tclComment')
call CheckGroup(5, 'iApply', 'pdlCommand')
for n in [7, 8]
  call CheckGroup(n, 'iGetStatus', 'pdlCommand')
  call CheckGroup(n, '-clear', 'pdlOption')
endfor
call CheckGroup(9, 'iRead', 'tclString')
call CheckGroup(10, 'iApply', '')
call CheckGroup(11, '-clear', 'tclString')
call CheckGroup(12, 'iRead', 'tclString')
call CheckGroup(13, 'iRead', 'tclString')

" PDL switches are complete words, including scan switches.
call setline(1, ['iGetStatus -clear-pending', 'iApply -after$delay',
      \ 'iScan tap 4 -si.bad "0b11 00"', 'iScan tap 4 -si "0b11 00"',
      \ 'iApply -after 2ns; iGetStatus -clear'])
call CheckGroup(1, '-clear', '')
call CheckGroup(2, '-after', '')
call CheckGroup(2, '$delay', 'tclVarRef')
call CheckGroup(3, '-si', '')
call CheckGroup(3, '00', 'tclString')
call CheckGroup(4, '-si', 'pdlOption')
call CheckGroup(4, '00', 'pdlNumber')
call CheckGroup(5, '-after', 'pdlOption')
call CheckGroup(5, '-clear', 'pdlOption')

" K05 and D11. Tcl Level 1 permits additional physical word separators.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/level-one-space.pdl')
for gap in ["\x0b", "\x0c"]
  call setline(1, [gap . '# iWrite', 'iApply;' . gap . '# iReset',
        \ 'iWrite' . gap . 'r' . gap . '0b11',
        \ 'iGetStatus' . gap . '-clear',
        \ 'iCall' . gap . 'read 0b01',
        \ 'iProc' . gap . 'f' . gap . '{iReset}' . gap . '{' . gap . '# body',
        \ ' iApply', '}', 'iScan tap 4 -si' . gap . '{0b11 00}',
        \ 'iNote {a;' . gap . '# literal}', 'set note "# comment"'])
  call CheckGroup(1, 'iWrite', 'tclComment')
  call CheckGroup(2, 'iReset', 'tclComment')
  call CheckGroup(3, '0b11', 'pdlNumber')
  call CheckGroup(4, '-clear', 'pdlOption')
  call CheckGroup(5, 'read', 'pdlProcedure')
  call CheckGroup(5, '0b01', 'pdlNumber')
  call CheckGroup(6, 'f', 'pdlProcedure')
  call CheckGroup(6, 'iReset', '')
  call CheckGroup(6, '#', 'tclComment')
  call CheckGroup(7, 'iApply', 'pdlCommand')
  call CheckGroup(9, '00', 'pdlNumber')
  call CheckGroup(10, '#', '')
  call CheckGroup(11, '#', 'tclString')
endfor

" Only known literal PDL words may take the opening quote from Tcl.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/unrelated-words.pdl')
call setline(1, ['"iUnknown" 0b1', 'iApply', 'set x ["iOther" 0b1]', 'iReset'])
call CheckGroup(1, 'iUnknown', 'tclString')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iOther', 'tclString')
call CheckGroup(4, 'iReset', 'pdlCommand')

" A Tcl string still needs its leading separator after a PDL command.
for gap in ["\x0b", "\x0c"]
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/quoted-separator.pdl')
  call setline(1, ['iCall' . gap . '"read" 0b1', 'iApply',
        \ 'iProc' . gap . '"name" {x} {# body', ' iApply', '}',
        \ 'iProc f' . gap . '"x" {# body', ' iApply', '}',
        \ 'iScan tap 4 -si' . gap . '"0b11 $bits"',
        \ 'iScan tap 4 -so' . gap . '"0b11 00"', 'iApply'])
  call CheckGroup(1, 'read', 'tclString')
  call CheckGroup(1, '0b1', 'pdlNumber')
  call CheckGroup(3, 'name', 'tclString')
  call CheckGroup(3, '#', 'tclComment')
  call CheckGroup(6, 'x', 'tclString')
  call CheckGroup(6, '#', 'tclComment')
  call CheckGroup(9, '0b11', 'tclString')
  call CheckGroup(9, '$bits', 'tclVarRef')
  call CheckGroup(10, '00', 'pdlNumber')
  for n in [2, 4, 7, 11]
    call CheckGroup(n, 'iApply', 'pdlCommand')
  endfor
endfor

" Level 1. A global Tcl command keeps the same data and script positions.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/global.pdl')
call setline(1, ['::set x {iRead}; iApply', '::::set x {iApply}', '::dict set d key {iReset}',
      \ 'set x [::list [iGetStatus -clear] {iWrite}]', '::foreach x {iRead iWrite} {iReset}',
      \ '::lmap x {iApply} {iWrite r 0b1}', '::proc f {iReset} {iApply}',
      \ '::switch $op {iRead {iApply} default {iReset}}',
      \ 'set x [::switch [iGetStatus -clear] {iWrite {iRead r}}]',
      \ '::if {$ok} {# first', ' iApply', '}',
      \ '::if {$x} {iReset} else {# second', ' iWrite r 0b1', '}',
      \ '::while {$ok} {# loop', ' iRead r', '}',
      \ '::iWrite r 0b1', 'tools::set x {iApply}', '::set x [::list {iCall}]'])
for [n, word] in [[1, 'iRead'], [2, 'iApply'], [3, 'iReset'], [4, 'iWrite'], [5, 'iRead'],
      \ [6, 'iApply'], [7, 'iReset'], [8, 'iRead'], [9, 'iWrite'], [19, 'iWrite'], [21, 'iCall']]
  call CheckGroup(n, word, '')
endfor
for [n, word] in [[1, 'iApply'], [4, 'iGetStatus'], [5, 'iReset'], [6, 'iWrite'], [7, 'iApply'],
      \ [8, 'iApply'], [8, 'iReset'], [9, 'iGetStatus'], [9, 'iRead'], [11, 'iApply'],
      \ [14, 'iWrite'], [17, 'iRead'], [20, 'iApply']]
  call CheckGroup(n, word, 'pdlCommand')
endfor
for n in [10, 13, 16]
  call CheckGroup(n, '#', 'tclComment')
endfor
call CheckGroup(4, '-clear', 'pdlOption')
call CheckGroup(6, '0b1', 'pdlNumber')
call CheckGroup(8, 'switch', 'tclConditional')
call CheckGroup(9, '-clear', 'pdlOption')

" K04 and T11. Only a literal list constructor supplies commands or options.
call setline(1, ['::eval [list iRead r]', 'eval [::list iWrite r 0b1]',
      \ '::eval [::list {iGetStatus} -clear]', 'set x "[::eval [::list iRead r]]"',
      \ '{*}[::list iGetStatus] -clear', '{*}[::list {iCall}] read 0b1',
      \ 'iGetStatus {*}[::list -clear]', 'iCall {*}[::list u.ns::run 0b1]',
      \ 'iScan tap 4 {*}[::list -si] {*}[::list {0b11 00}]',
      \ 'iRunLoop {*}[::list -time] {1.0ns}', 'set x [::list iRead r]',
      \ 'iGetStatus {*}[list-other -clear]', 'iGetStatus {*}[list::custom -clear]',
      \ 'iGetStatus {*}[ns::list -clear]', 'set x [{*}[::list iCall] run 0b1]'])
for [n, word] in [[1, 'iRead'], [2, 'iWrite'], [3, 'iGetStatus'], [4, 'iRead'],
      \ [5, 'iGetStatus'], [6, 'iCall'], [15, 'iCall']]
  call CheckGroup(n, word, 'pdlCommand')
endfor
for n in [3, 5, 7]
  call CheckGroup(n, '-clear', 'pdlOption')
endfor
call CheckGroup(6, 'read', 'pdlProcedure')
call CheckGroup(7, 'list', 'tclCommand')
call CheckGroup(8, 'u.ns::run', 'pdlProcedure')
call CheckGroup(9, '-si', 'pdlOption')
call CheckGroup(9, '00', 'pdlNumber')
call CheckGroup(10, 'ns', 'pdlNumber')
call CheckGroup(11, 'iRead', '')
for n in [12, 13, 14]
  call CheckGroup(n, '-clear', 'tclEmbeddedStatement')
endfor
call CheckGroup(15, 'run', 'pdlProcedure')

call setline(1, ['iGetStatus {*}[list\', ' -clear]', 'iGetStatus {*}[::list\', ' -clear]',
      \ 'iGetStatus {*}[list] -clear', 'iGetStatus {*}[list\x20 -clear]'])
for n in [1, 3]
  call CheckGroup(n, '\', 'tclLineContinue')
  call CheckGroup(n + 1, '-clear', 'pdlOption')
endfor
call CheckGroup(5, ']', 'Delimiter')
call CheckGroup(5, '-clear', 'pdlOption')
call CheckGroup(6, '-clear', 'tclEmbeddedStatement')

" P4 and Level 1. Tcl switch patterns are data, each body is a script.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/switch.pdl')
call setline(1, ['switch $op {iRead {iWrite pin 0b1} iApply {iReset}}; iRelease pin',
      \ 'switch -glob -- $op {', '  iRead -', '  iWrite {iCall read 0b1}',
      \ '  {iReset} {iApply}', '  default {iRead r}', '}', 'iApply',
      \ 'switch -regexp -matchvar m -- $op {iWrite {iGetStatus -clear}}',
      \ 'switch $op {iRead {if {$ok} {iApply}} iWrite {iReset}}',
      \ 'switch $op {iRead {iNote {done}; iWrite r 0b1} default {iApply}}'])
for [n, word] in [[1, 'iRead'], [1, 'iApply'], [3, 'iRead'], [4, 'iWrite'],
      \ [5, 'iReset'], [9, 'iWrite'], [10, 'iRead'], [10, 'iWrite'], [11, 'iRead']]
  call CheckGroup(n, word, '')
endfor
for [n, word] in [[1, 'iWrite'], [1, 'iReset'], [1, 'iRelease'], [4, 'iCall'],
      \ [5, 'iApply'], [6, 'iRead'], [8, 'iApply'], [9, 'iGetStatus'],
      \ [10, 'iApply'], [10, 'iReset'], [11, 'iNote'], [11, 'iWrite'], [11, 'iApply']]
  call CheckGroup(n, word, 'pdlCommand')
endfor
call CheckGroup(1, '0b1', 'pdlNumber')
call CheckGroup(4, 'read', 'pdlProcedure')
call CheckGroup(9, '-clear', 'pdlOption')

call setline(1, ['switch -- $op {{iRead} {iWrite r 0b1} "iReset" {iApply}}',
      \ 'switch $op {iRead iReset default iApply}',
      \ 'switch $op {iWrite "iRead pin" default {iApply}}',
      \ 'switch $op {iRead {# iApply', '  iWrite r 0b1', '} iReset {iApply}}',
      \ 'if {$x eq {iRead}} {# iApply', '  iReset', '}', 'iRead r'])
call CheckGroup(1, 'iRead', '')
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iRead', '')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iRead', 'pdlCommand')
call CheckGroup(3, 'iApply', 'pdlCommand')
call CheckGroup(4, 'iApply', 'tclComment')
call CheckGroup(5, 'iWrite', 'pdlCommand')
call CheckGroup(6, 'iReset', '')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, 'iApply', 'tclComment')
call CheckGroup(8, 'iReset', 'pdlCommand')
call CheckGroup(10, 'iRead', 'pdlCommand')

call setline(1, ['switch $op {a "puts ok" b {iReset}}', 'iApply'])
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')

call setline(1, ['switch $op {a {string length {#data}; iApply} b {iReset}}; iRead r',
      \ 'iApply', 'iWrite x 0b1', 'iReset',
      \ 'switch -- $op {a {iCall f} default {iRead r}}'])
call CheckGroup(1, '#data', '')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iWrite', 'pdlCommand')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(5, 'default', 'tclLabel')

call setline(1, ['set x [concat if {args} {#value}]; iRead r',
      \ 'concat while {arg} {#value}; iApply',
      \ 'if {$x} {iRead r} elseif {$y} {# iApply', '  iReset', '}'])
call CheckGroup(1, '#value', '')
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iApply', 'tclComment')
call CheckGroup(4, 'iReset', 'pdlCommand')

" A Tcl value can contain PDL names, even after a substitution.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/tcl-values.pdl')
call setline(1, ['dict set d key {iApply}; iRead pin',
      \ 'set d [dict create op {iWrite} next {iReset}]; iApply',
      \ 'dict for {key value} $d {iApply}',
      \ 'set a [list [iGetStatus -clear] tail {iWrite}]; iReset',
      \ 'set b [list [list [iRead a]] {iApply}]; iReset',
      \ 'if {$name eq {iRead}} {iApply}', 'while {$name ne {iWrite}} {iReset}',
      \ 'if {[iGetStatus -clear] && $name eq {iWrite}} {iApply}',
      \ 'if {$ok} {# iApply', ' iReset', '}'])
for [n, word] in [[1, 'iApply'], [2, 'iWrite'], [2, 'iReset'], [4, 'iWrite'],
      \ [5, 'iApply'], [6, 'iRead'], [7, 'iWrite'], [8, 'iWrite']]
  call CheckGroup(n, word, '')
endfor
for [n, word] in [[1, 'iRead'], [2, 'iApply'], [3, 'iApply'], [4, 'iGetStatus'],
      \ [4, 'iReset'], [5, 'iRead'], [5, 'iReset'], [6, 'iApply'], [7, 'iReset'],
      \ [8, 'iGetStatus'], [8, 'iApply'], [10, 'iReset']]
  call CheckGroup(n, word, 'pdlCommand')
endfor
call CheckGroup(8, '-clear', 'pdlOption')
call CheckGroup(9, 'iApply', 'tclComment')

" Semicolons inside keys and substitutions do not end a dictionary command.
call setline(1, ['dict set d "a;b" {iApply}; iReset',
      \ 'dict create [set x 1; set x] {iWrite}; iApply',
      \ 'dict set d a\;b {iRead}; iReset'])
call CheckGroup(1, 'iApply', '')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iWrite', '')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iRead', '')
call CheckGroup(3, 'iReset', 'pdlCommand')

" Protected separators do not turn a later argument into a script.
call setline(1, ['set a [list "a;b" {iRead}]; iApply',
      \ 'set a [list a\;b {iReset}]; iWrite r 0b1',
      \ 'set a [list [set key 1; set key] {iApply}]; iRead r',
      \ 'dict exists $d {iRead}; iApply', 'dict keys $d {iReset}; iRead pin',
      \ 'dict update d k v {iApply}', 'list a; if {$ok} {iReset}'])
for [n, word] in [[1, 'iRead'], [2, 'iReset'], [3, 'iApply'], [4, 'iRead'], [5, 'iReset']]
  call CheckGroup(n, word, '')
endfor
for [n, word] in [[1, 'iApply'], [2, 'iWrite'], [3, 'iRead'], [4, 'iApply'],
      \ [5, 'iRead'], [6, 'iApply'], [7, 'iReset']]
  call CheckGroup(n, word, 'pdlCommand')
endfor

" P4. A substituted subject is executable. Escaped spaces stay in a pattern.
call setline(1, ['switch [iGetStatus -clear] {iRead {iWrite r 0b1} default {iReset}}',
      \ 'switch $op {a\ b {iApply} iRead {iReset}}; iWrite r 0b1',
      \ 'switch $op {a " iRead r" default {iReset}}',
      \ 'switch $op {a {iApply} iWrite {iReset}}; iRead pin'])
call CheckGroup(1, 'iGetStatus', 'pdlCommand')
call CheckGroup(1, '-clear', 'pdlOption')
call CheckGroup(1, 'iRead', '')
call CheckGroup(1, 'iWrite', 'pdlCommand')
call CheckGroup(1, '0b1', 'pdlNumber')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iRead', '')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iWrite', 'pdlCommand')
call CheckGroup(3, 'iRead', 'pdlCommand')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(4, 'iWrite', '')
call CheckGroup(4, 'iRead', 'pdlCommand')

call setline(1, ['switch [list [iGetStatus -clear]] {iRead {iReset} default {iApply}}',
      \ 'set x ["iOther" 0b1]; if {$x} {iRead r}', 'iApply'])
call CheckGroup(1, 'iGetStatus', 'pdlCommand')
call CheckGroup(1, '-clear', 'pdlOption')
call CheckGroup(1, 'iRead', '')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iOther', 'tclString')
call CheckGroup(2, 'iRead', 'pdlCommand')
call CheckGroup(3, 'iApply', 'pdlCommand')

" A glob character class and a semicolon are literal in the case list.
call setline(1, ['switch -glob $x {[ab]* {iApply} {iRead} {iReset}}',
      \ 'switch $op {a;b {iReset} {iRead} {iApply}}',
      \ 'switch $x {a {iRead} [ab] {iWrite} {iApply} {iReset}}'])
call CheckGroup(1, 'glob', 'tclCommand')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(1, 'iRead', '')
call CheckGroup(2, 'iRead', '')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iWrite', 'pdlCommand')
call CheckGroup(3, 'iApply', '')
call CheckGroup(3, 'iReset', 'pdlCommand')

" Tcl permits then and else before braced scripts.
call setline(1, ['if {$x} then {# iRead', '  iApply', '} elseif {$y} then {# iWrite',
      \ '  iReset', '} else {# iCall', '  iWrite r 0b1', '}',
      \ 'concat {data} else {#value}; iRead r', 'concat then {#value}; iApply'])
call CheckGroup(1, 'iRead', 'tclComment')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'iWrite', 'tclComment')
call CheckGroup(4, 'iReset', 'pdlCommand')
call CheckGroup(5, 'iCall', 'tclComment')
call CheckGroup(6, 'iWrite', 'pdlCommand')
call CheckGroup(8, '#value', '')
call CheckGroup(8, 'iRead', 'pdlCommand')
call CheckGroup(9, 'iApply', 'pdlCommand')

call setline(1, ['if {$x} {iApply}; concat {data} else {#value}; iRead r',
      \ 'if {$ok} {iWrite r 0b1; iApply} else {# iRead', '  iReset', '}',
      \ 'dict set d [set k x] "a;b" {iRead}; iApply',
      \ 'dict set d [set k x] a\;b {iWrite}; iReset',
      \ 'set x [list ["iOther" 0b1] {iRead}]; iApply', 'iReset'])
call CheckGroup(1, '#value', '')
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(2, 'iRead', 'tclComment')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(5, 'iRead', '')
call CheckGroup(5, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iWrite', '')
call CheckGroup(6, 'iReset', 'pdlCommand')
call CheckGroup(7, 'iOther', 'tclString')
call CheckGroup(7, 'iRead', '')
call CheckGroup(7, 'iApply', 'pdlCommand')
call CheckGroup(8, 'iReset', 'pdlCommand')

call setline(1, ['dict create [set x [list 1]; set x] {iWrite}; iReset',
      \ 'set a [list ["iGetStatus" -clear] {iRead}]; iApply'])
call CheckGroup(1, 'iWrite', '')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iGetStatus', 'pdlCommand')
call CheckGroup(2, '-clear', 'pdlOption')
call CheckGroup(2, 'iRead', '')
call CheckGroup(2, 'iApply', 'pdlCommand')

" A quoted or braced closing bracket does not terminate a substitution.
call setline(1, ['list [list {]}] {iRead}; iApply',
      \ 'list [format "%s];" foo] {iWrite}; iReset'])
call CheckGroup(1, 'iRead', '')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iWrite', '')
call CheckGroup(2, 'iReset', 'pdlCommand')

" Quoted words in Tcl expressions and foreach data are not executable.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/expression-strings.pdl')
call setline(1, ['if {"iCall" eq $cmd} {iApply}',
      \ 'set y [expr {"iApply" eq $cmd}]',
      \ 'while { "iRead" eq $x } {iReset}',
      \ 'foreach word {"iRead" iApply} {iRead $word}',
      \ 'if {[iGetStatus -clear]} { "iWrite" pin 0b1 }'])
call CheckGroup(1, 'iCall', 'tclString')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iApply', 'tclString')
call CheckGroup(3, 'iRead', 'tclString')
call CheckGroup(3, 'iReset', 'pdlCommand')
call CheckGroup(4, 'iRead', 'tclString')
call CheckGroup(4, 'iRead $word', 'pdlCommand')
call CheckGroup(5, 'iGetStatus', 'pdlCommand')
call CheckGroup(5, 'iWrite', 'pdlCommand')

" P4. A loop may bind several lists. Its final argument is a script.
call setline(1, ['foreach x {iRead iWrite} y {iCall read} {iApply}',
      \ 'lmap {x y} {iRead 0b1} {iWrite $x $y}',
      \ 'foreach x {iRead', 'iReset} {iApply}', 'foreach x $items {iRead $x}'])
call CheckGroup(1, 'iRead', '')
call CheckGroup(1, 'iCall', '')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iRead', '')
call CheckGroup(2, 'iWrite', 'pdlCommand')
call CheckGroup(3, 'iRead', '')
call CheckGroup(4, 'iReset', '')
call CheckGroup(4, 'iApply', 'pdlCommand')
call CheckGroup(5, 'iRead', 'pdlCommand')

call setline(1, ['foreach [iGetStatus] {1 2} {iApply}',
      \ 'foreach x {1 2} [iGetStatus] {3 4} {iApply}',
      \ 'set x "[eval [list {iGetStatus} -clear]]"', 'iReset'])
for n in [1, 2, 3]
  call CheckGroup(n, 'iGetStatus', 'pdlCommand')
endfor
call CheckGroup(3, '-clear', 'pdlOption')
call CheckGroup(4, 'iReset', 'pdlCommand')

" K04, S02 and T11. The first word can be wrapped after expansion.
for prefix in ['{*}{} ', 'eval [list ', '{*}[list ']
  let close = prefix =~# 'list' ? ']' : ''
  call setline(1, [prefix . '"iGetStatus" -clear' . close,
        \ prefix . '{iCall} read 0b01' . close,
        \ prefix . '"iUnknown" -clear' . close, 'iApply'])
  call CheckGroup(1, 'iGetStatus', 'pdlCommand')
  call CheckGroup(1, '-clear', 'pdlOption')
  call CheckGroup(2, 'iCall', 'pdlCommand')
  call CheckGroup(2, 'read', 'pdlProcedure')
  call CheckGroup(2, '0b01', 'pdlNumber')
  call CheckGroup(3, 'iUnknown', 'tclString')
  call CheckGroup(4, 'iApply', 'pdlCommand')
endfor

call setline(1, ['proc foreach {x} {iRead r 0b1}',
      \ 'foreach x $names y {iRead iReset} {iApply}',
      \ '{*}[list {iCall}] read 0b01', '{*}[list "iGetStatus"] -clear',
      \ '{*}[list "iTopProc"] run {iReset} {iApply}',
      \ 'set x [eval [list {iGetStatus} -clear]]', 'iCall {*}[list run-other 0b1]'])
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(2, 'iRead', '')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'read', 'pdlProcedure')
call CheckGroup(3, '0b01', 'pdlNumber')
call CheckGroup(4, '-clear', 'pdlOption')
call CheckGroup(5, 'run', 'pdlProcedure')
call CheckGroup(5, 'iReset', '')
call CheckGroup(5, 'iApply', 'pdlCommand')
call CheckGroup(6, '-clear', 'pdlOption')
call CheckGroup(7, 'run-other', '')

" K05. Physical separators also apply to literal expansions and scan data.
for gap in ["\x0b", "\x0c"]
  call setline(1, ['iScan tap 4' . gap . '{*}{-so {0b00 11}}',
        \ 'iScan tap 4 -so {0b00' . gap . '11}',
        \ 'iCall' . gap . '{*}[list read 0b01]',
        \ 'iProc' . gap . '{*}{run {} {iApply}}',
        \ 'iGetStatus' . gap . '{*}{-clear}', 'iApply',
        \ 'eval' . gap . '[list' . gap . '"iRead" r 0b11]',
        \ 'iCall {*}[list' . gap . 'read 0b1]'])
  call CheckGroup(1, '-so', 'pdlOption')
  call CheckGroup(1, '11', 'pdlNumber')
  call CheckGroup(2, '11', 'pdlNumber')
  call CheckGroup(3, 'read', 'pdlProcedure')
  call CheckGroup(3, '0b01', 'pdlNumber')
  call CheckGroup(4, 'run', 'pdlProcedure')
  call CheckGroup(4, 'iApply', 'pdlCommand')
  call CheckGroup(5, '-clear', 'pdlOption')
  call CheckGroup(6, 'iApply', 'pdlCommand')
  call CheckGroup(7, 'iRead', 'pdlCommand')
  call CheckGroup(7, '0b11', 'pdlNumber')
  call CheckGroup(8, 'read', 'pdlProcedure')
endfor

" P4. Deep list items and ordinary Tcl formals are data. The body runs.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/list-boundaries.pdl')
let nested = repeat('{', 24) . 'iRead' . repeat('}', 24)
call setline(1, ['foreach x ' . nested . ' y {iReset} {iApply}',
      \ 'lmap {x y} ' . nested . ' {iWrite pin 0b11}',
      \ 'proc helper {iRead iApply} {iWrite pin 0b01}',
      \ 'proc ns::helper {{iReset {iApply}}} {iRead pin}',
      \ 'set names {"iRead" x}; iApply', 'iCall play 0b1',
      \ 'foreach x {{{{iWrite', 'iRead}}}} {iApply}',
      \ 'proc worker {iWrite} {iCall play 0b01}'])
for [n, word] in [[1, 'iRead'], [1, 'iReset'], [2, 'iRead'],
      \ [3, 'iRead'], [3, 'iApply'], [4, 'iReset'], [4, 'iApply'],
      \ [7, 'iWrite'], [8, 'iRead'], [9, 'iWrite']]
  call CheckGroup(n, word, '')
endfor
for [n, word] in [[1, 'iApply'], [2, 'iWrite'], [3, 'iWrite'],
      \ [4, 'iRead'], [5, 'iApply'], [6, 'iCall'], [8, 'iApply'], [9, 'iCall']]
  call CheckGroup(n, word, 'pdlCommand')
endfor
call CheckGroup(5, 'iRead', 'tclString')
call CheckGroup(9, 'play', 'pdlProcedure')

" Braces protect a quoted bracket expression from PDL evaluation.
call setline(1, ['set x {"[iGetStatus -clear]"}',
      \ 'set y {"[list [iGetStatus -clear]]"}',
      \ 'set x "[iGetStatus -clear]"', 'iApply',
      \ 'set x {first "second" "[iGetStatus -clear]"}',
      \ 'foreach v {one "[iGetStatus -clear]"} {iApply}',
      \ 'proc f {{v "[iGetStatus -clear]"}} {iReset}',
      \ 'iProc f {{v "[iGetStatus -clear]"}} {iRead r}',
      \ 'iNote {prefix "[iGetStatus -clear]"}; iApply',
      \ 'iNote {"[iGetStatus -clear]"}; iApply',
      \ 'iProc f "[iGetStatus -clear]" {iApply}',
      \ 'set x {prefix "[iGetStatus {-clear}]"}; iReset',
      \ 'set x {prefix "a {b} [iGetStatus -clear]"}; iReset', 'iApply'])
for n in [1, 2, 5, 6, 7, 8, 9, 10, 12, 13]
  for token in ['iGetStatus', '-clear']
    let group = synID(n, stridx(getline(n), token) + 1, 1)
    call assert_equal(synIDtrans(hlID('tclEmbeddedStatement')), synIDtrans(group), token)
  endfor
endfor
call CheckGroup(2, 'list', 'tclCommand')
call CheckGroup(3, 'iGetStatus', 'pdlCommand')
call CheckGroup(3, '-clear', 'pdlOption')
call CheckGroup(4, 'iApply', 'pdlCommand')
call CheckGroup(6, 'iApply', 'pdlCommand')
call CheckGroup(7, 'iReset', 'pdlCommand')
call CheckGroup(8, 'iRead', 'pdlCommand')
call CheckGroup(9, 'iApply', 'pdlCommand')
call CheckGroup(10, 'iApply', 'pdlCommand')
call CheckGroup(11, 'iGetStatus', 'pdlCommand')
call CheckGroup(11, '-clear', 'pdlOption')
call CheckGroup(12, 'iReset', 'pdlCommand')
call CheckGroup(13, 'iReset', 'pdlCommand')
call CheckGroup(14, 'iApply', 'pdlCommand')

" A Tcl substitution can supply a list item before a literal braced word.
call setline(1, ['set a [list [iRead r] {iApply}]; iReset',
      \ 'set a [list first [iGetStatus -clear] {iWrite}]; iApply',
      \ 'set a [list [set x] {iRead} {iReset}]; iApply'])
call CheckGroup(1, 'iRead', 'pdlCommand')
call CheckGroup(1, 'iApply', '')
call CheckGroup(1, 'iReset', 'pdlCommand')
call CheckGroup(2, 'iGetStatus', 'pdlCommand')
call CheckGroup(2, '-clear', 'pdlOption')
call CheckGroup(2, 'iWrite', '')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, 'set x', 'tclCommand')
call CheckGroup(3, 'iRead', '')
call CheckGroup(3, 'iReset', '')
call CheckGroup(3, 'iApply', 'pdlCommand')

" Editing an unfinished Tcl list must leave later commands visible.
for opener in ['proc helper {arg', 'foreach x {a b', 'lmap x {a b']
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/unfinished-' . split(opener)[0] . '.pdl')
  call setline(1, [opener, 'iApply', 'iProc p {} { iRead r; iApply }', 'iWrite x 0b1'])
  call CheckGroup(2, 'iApply', 'pdlCommand')
  call CheckGroup(3, 'iProc', 'pdlCommand')
  call CheckGroup(3, 'iRead', 'pdlCommand')
  call CheckGroup(4, 'iWrite', 'pdlCommand')
endfor

" 7.9.5 and 7.9.8. Only a complete literal target names a procedure.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/procedure-paths.pdl')
call setline(1, ['iCall run-other 0b1', 'iCall u.run$mode 0b1',
      \ 'iCall run[set mode] 0b1', 'iCall u.top.ns::run 0b1',
      \ 'iCall run:: 0b1', 'iCall u..run 0b1',
      \ 'iProc run$mode {iReset} {iApply}', 'iCall {*}[list u..run 0b1]',
      \ 'iCall {u.top.ns::run} 0b1', 'iCall {*}[list u.top.ns::run 0b1]'])
for n in [1, 2, 3, 5, 6, 7, 8]
  call CheckGroup(n, 'run', '')
endfor
call CheckGroup(2, '$mode', 'tclVarRef')
call CheckGroup(3, 'set', 'tclCommand')
call CheckGroup(7, '$mode', 'tclVarRef')
call CheckGroup(7, 'iReset', '')
call CheckGroup(7, 'iApply', 'pdlCommand')
for n in [4, 9, 10]
  call CheckGroup(n, 'u.top.ns::run', 'pdlProcedure')
endfor
for n in [2, 3, 4, 9, 10]
  call CheckGroup(n, '0b1', 'pdlNumber')
endfor

call setline(1, ['iProc run[set suffix] {iReset} {iApply}',
      \ 'iTopProc run[format "%s" $x] {iWrite} {iRead pin}'])
call CheckGroup(1, 'run', '')
call CheckGroup(1, 'set', 'tclCommand')
call CheckGroup(1, 'iReset', '')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, '$x', 'tclVarRef')
call CheckGroup(2, 'iWrite', '')
call CheckGroup(2, 'iRead', 'pdlCommand')
for gap in ["\x0b", "\x0c"]
  call setline(1, ['foreach x' . gap . nested . ' {iApply}',
        \ 'proc f' . gap . '{iWrite} {iRead r}'])
  call CheckGroup(1, 'iRead', '')
  call CheckGroup(1, 'iApply', 'pdlCommand')
  call CheckGroup(2, 'iWrite', '')
  call CheckGroup(2, 'iRead', 'pdlCommand')
endfor
unlet nested

" The syntax inventory includes IEEE options even where tools omit them.
let options = split('version iProcNameSpace sync ir chain si so stable capture update'
      \ . ' broadcast together source freqMultiplier freqDivider tck sck time begin end'
      \ . ' comment status bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
      \ . ' end_in_pause persistent ignore_when_value_already_present skip_model_state_simulation'
      \ . ' period error_on_conflict after release not_persistent')
for prefix in ['iApply ', '{*}[list iApply arg] ', '{*}{{iApply} arg} ']
  call setline(1, map(copy(options), 'prefix . "-" . v:val'))
  for i in range(len(options))
    call CheckGroup(i + 1, '-' . options[i], 'pdlOption')
  endfor
endfor
call setline(1, ['iNote "-after -period"', '# -not_persistent',
      \ 'iOverrideScanInterface s -captureEn on -updateEn off'])
call CheckGroup(1, '-after', 'tclString')
call CheckGroup(2, '-not_persistent', 'tclComment')
call CheckGroup(3, '-captureEn', '')
call CheckGroup(3, '-updateEn', '')

" IEEE count-first and the option-first spelling in Synopsys SLM patterns.
call setline(1, ['iRunLoop 4 -tck', 'iRunLoop -tck 4'])
call CheckGroup(1, '-tck', 'pdlOption')
call CheckGroup(2, '-tck', 'pdlOption')

call setline(1, ['iScan tap 4 -si \', '  "0b11 00" -so \', '  {0b00 11}', 'iApply'])
call CheckGroup(1, '\', 'tclLineContinue')
call CheckGroup(2, '00"', 'pdlNumber')
call CheckGroup(3, '11}', 'pdlNumber')
call CheckGroup(4, 'iApply', 'pdlCommand')

call setline(1, ['iScan tap 4 -si "0b01', 'iApply',
      \ 'iScan tap 4 -so "0xA', 'iRead r', 'iScan tap 4 -si "0b01', '11"'])
call CheckGroup(1, '-si', 'pdlOption')
call CheckGroup(2, 'iApply', 'pdlCommand')
call CheckGroup(3, '-so', 'pdlOption')
call CheckGroup(4, 'iRead', 'pdlCommand')
call CheckGroup(5, '-si', 'pdlOption')
call CheckGroup(6, '11', 'pdlNumber')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/plain.tcl')
call assert_equal('tcl', &filetype)
call setline(1, 'iWrite register 0b1')
call assert_notequal('pdlCommand', synIDattr(synID(1, 1, 1), 'name'))
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/plain.cpp')
call assert_equal('cpp', &filetype)

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/new.icl')
call assert_equal('icl', &filetype, 'new ICL buffer')
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/new.pdl')
call assert_equal('pdl', &filetype, 'new PDL buffer')

execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/keywords.icl')
for line in range(1, line('$'))
  call assert_match('^icl', synIDattr(synID(line, 1, 1), 'name'), getline(line))
endfor
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/keywords.pdl')
for line in range(1, line('$'))
  call assert_equal('pdlCommand', synIDattr(synID(line, 1, 1), 'name'), getline(line))
endfor

" Long braced lists must preserve native Tcl data out to the final item.
execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/long-list.pdl')
setlocal synmaxcol=0
let items = 'set payload [list ' . repeat('{iApply} ', 1600) . ']'
call setline(1, [items, 'iRead r 0b1'])
let started = reltime()
call assert_equal('', synIDattr(synID(1, strridx(items, 'iApply') + 1, 1), 'name'))
let list_time = printf('Tcl list bytes=%d seconds=%s', strlen(items), reltimestr(reltime(started)))
call CheckGroup(2, 'iRead', 'pdlCommand')

" Bound repeated matches and leave the following command executable.
let many = 'set x [list ' . repeat('{iRead} ', 20000) . '{iApply {iReset}}]; iWrite pin 0b1'
call setline(1, many)
call CheckGroup(1, 'iRead', '')
call assert_equal('', synIDattr(synID(1, strridx(many, 'iRead') + 1, 1), 'name'))
call CheckGroup(1, 'iReset', '')
call CheckGroup(1, 'iWrite', 'pdlCommand')
unlet many

" Long lists of ordinary words must fit the editor's default maxmempattern.
let words = 'set payload [list ' . repeat('word ', 5000) . '{iApply}]'
call setline(1, words)
call CheckGroup(1, 'iApply', '')

" Keep Tcl variables, commands and quotes on either side of a batch boundary.
let mixed = 'set data [list ' . repeat('item {iRead} ', 64) . 'v$idx "iApply" {iWrite}]; iReset'
call setline(1, mixed)
call CheckGroup(1, '$idx', 'tclVarRef')
call CheckGroup(1, 'iApply', 'tclString')
call CheckGroup(1, 'iWrite', '')
call CheckGroup(1, 'iReset', 'pdlCommand')
unlet mixed

" Test each command opener after a long run of whitespace.
let indent = repeat(' ', 5000)
call setline(1, [indent . 'iApply', indent . '{*}{iReset}', indent . '\', '  iRead r'])
call CheckGroup(1, ' ', '')
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iReset', 'pdlCommand')
call CheckGroup(3, '\', 'tclLineContinue')
call CheckGroup(4, 'iRead', 'pdlCommand')

" A long run of Tcl data lists may be followed by executable lists.
let lists = repeat('set x [list iRead]; ', 400)
call setline(1, [lists . 'eval   [list iApply]', '{*}[list iCall run [set x]]'])
call assert_equal('', synIDattr(synID(1, strridx(lists, 'iRead') + 1, 1), 'name'))
call CheckGroup(1, 'iApply', 'pdlCommand')
call CheckGroup(2, 'iCall', 'pdlCommand')
call CheckGroup(2, 'run', 'pdlProcedure')
call CheckGroup(2, 'set', 'tclCommand')

" A long list of defaults must fit the editor's pattern memory limit.
call setline(1, ['iProc f {' . repeat('{x {default}} ', 1500) . '} {# body', ' iReset', '}'])
call CheckGroup(1, '#', 'tclComment')
call CheckGroup(2, 'iReset', 'pdlCommand')

" Multiple scripts on one line must keep their final command and data groups.
let scripts = repeat('if {$x} {iApply}; ', 400) . 'set value {iRead}'
let notes = repeat('iNote {hello}; iApply; ', 400) . 'iRead r 0b1'
call setline(1, [scripts, notes, 'foreach x $list {iRead r}', 'set data [list cmd {iWrite}]'])
let started = reltime()
call assert_equal('pdlCommand', synIDattr(synID(1, strridx(scripts, 'iApply') + 1, 1), 'name'))
call CheckGroup(1, 'iRead', '')
call CheckGroup(2, 'iRead', 'pdlCommand')
let script_time = printf('Tcl scripts bytes=%d seconds=%s', strlen(scripts) + strlen(notes), reltimestr(reltime(started)))
call CheckGroup(3, 'iRead', 'pdlCommand')
call CheckGroup(4, 'iWrite', '')

" Force syntax queries across representative ~1 MB buffers, not just file loading.
let timings = [list_time, script_time]
for language in ['icl', 'pdl']
  execute 'edit! ' . fnameescape($ICL_PDL_TEMP . '/large.' . language)
  let sample = language ==# 'icl'
        \ ? "ScanRegister reg[31:0] { ScanInSource scan_in; CaptureSource data_in; ResetValue 32'h00000000; } // note"
        \ : 'iWrite instrument.register[31:0] 0x12345678; iRead instrument.register[31:0] 0x12345678; iApply; # note'
  call setline(1, repeat([sample], 10000))
  let started = reltime()
  let expected = language ==# 'icl' ? 'iclDeclaration' : 'pdlCommand'
  for line in range(1, line('$'))
    call assert_equal(expected, synIDattr(synID(line, 1, 1), 'name'))
    call synID(line, strlen(sample), 1)
  endfor
  call add(timings, printf('%s bytes=%d seconds=%s', language,
        \ (strlen(sample) + 1) * line('$'), reltimestr(reltime(started))))
endfor
call writefile(timings, $ICL_PDL_TEMP . '/timings')
let helpfile = globpath(&runtimepath, 'doc/vim-icl-pdl-modern.txt', 0, 1)[0]
execute 'helptags ' . fnameescape(fnamemodify(helpfile, ':h'))
help vim-icl-pdl-modern
call assert_equal('help', &filetype)
call assert_equal('vim-icl-pdl-modern.txt', expand('%:t'))

call writefile(v:errors, $ICL_PDL_RESULT)
if !empty(v:errors)
  cquit
endif
qa!
