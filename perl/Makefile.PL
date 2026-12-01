use ExtUtils::MakeMaker;

$CC = $ENV{CXX} || 'g++';
$libs = '-L.. -lldetect';

WriteMakefile(
    NAME		=> 'LDetect',
    VERSION_FROM	=> 'LDetect.pm',
    OPTIMIZE		=> '-Os',
    OBJECT		=> "LDetect.o ",
    CC			=> $CC,
    LD			=> $CC,
    XSOPT		=> '-C++',
    INC			=> '-I..',
    LIBS		=> [$libs],
    DEFINE		=> ($ENV{CXXSTD} || '-std=gnu++26'),
);
